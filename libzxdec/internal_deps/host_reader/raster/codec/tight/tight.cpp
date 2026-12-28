// SPDX-License-Identifier: Apache-2.0
#include "spatial.hpp"
#include "profile.hpp"
#include "src/workers.hpp"
#include <atomic>
#include <bit>
#include <cstring>
#include <exception>
#include <limits>
#include <mutex>
#include <numeric>
#include <thread>

namespace w271::tight {
namespace {
using namespace detail;
using Bytes=std::vector<uint8_t>;
using View=std::span<const uint8_t>;
void check(bool valid,const char* msg) { if(!valid) throw std::runtime_error(msg); }
uint32_t take(View& in,unsigned n) {
    check(in.size()>=n,"truncated tight header");
    uint32_t value=0;
    for(unsigned i=0;i<n;++i) value|=uint32_t(in[i])<<(8*i);
    in=in.subspan(n);
    return value;
}
template<class F> void parallel(unsigned count,unsigned threads,F f) {
    unsigned workers=std::max(1u,std::min(threads,count));
    if(workers==1) {
        for(unsigned i=0;i<count;++i) f(i);
        return;
    }
    std::atomic<unsigned> next{};
    std::exception_ptr error;
    std::mutex lock;
    auto run=[&]{
        try { for(unsigned i=next++;i<count;i=next++) f(i); }
        catch(...) { std::lock_guard guard(lock); if(!error) error=std::current_exception(); }
    };
    {
        w271::detail::Workers pool(workers-1);
        for(unsigned i=1;i<workers;++i) pool.start(run);
        run();
    }
    if(error) std::rethrow_exception(error);
}
size_t checked_count(uint32_t w,uint32_t h) {
    check(w && h && w<INT32_MAX && h<INT32_MAX && uint64_t(w)*h<=uint64_t(INT32_MAX)/4,
          "unsupported RGB8 stripe dimensions");
    return size_t(w)*h;
}
struct Sides {
    const int16_t *guide{}, *other{}, *along{}, *across{};
    std::array<Plane,2> aligned;
    Sides(const Plane& band,const Level* g,const Level* co,const Level* self,int direction) {
        if(g) guide=g->bands[direction].v.data();
        if(co) other=co->bands[direction].v.data();
        if(!self) return;
        for(int i=0;i<direction;++i) {
            const auto& src=self->bands[i];
            const int16_t* data=src.v.data();
            if(src.v.empty()) data=nullptr;
            else if(src.w!=band.w || src.h<band.h) {
                aligned[i]=Plane(band.w,band.h);
                for(int y=0;y<band.h;++y) for(int x=0;x<band.w;++x) aligned[i].at(x,y)=int16_t(src.get(x,y));
                data=aligned[i].v.data();
            }
            (i?across:along)=data;
        }
    }
};
bool lane_band(const Plane& p) { return p.w >= 32 && p.v.size() >= 256; }

void decode_band(View bytes,Plane& p,const Plane& low,const Sides& s,int direction,bool chroma,ModelOps model,bool lanes,
                 const uint8_t* stripe_end) {
    if(bytes.empty()) return;
    check(!p.v.empty(),"unexpected empty band's payload");
    try {
        const bool has_lookahead = stripe_end-(bytes.data()+bytes.size()) >= 3;
        model.decode({p.v.data(),low.v.data(),s.guide,s.other,s.along,s.across,p.w,p.h,low.w,low.h,direction,chroma,lanes&&lane_band(p)},
                     bytes.data(),bytes.size(),has_lookahead);
    } catch(int) { throw std::runtime_error("invalid conditional band"); }
}
inline int base_predict(const Plane& source,int x,int y) {
    if(!x) return y?source.get(0,y-1):0;
    if(!y) return source.get(x-1,0);
    int a=source.get(x-1,y),b=source.get(x,y-1),c=source.get(x-1,y-1);
    return std::clamp(a+b-c,std::min(a,b),std::max(a,b));
}
void decode_low(View bytes,Plane& p,ModelOps model,bool lanes,const uint8_t* stripe_end) {
    Plane zero(1,1);
    decode_band(bytes,p,zero,Sides(p,nullptr,nullptr,nullptr,0),0,false,model,lanes,stripe_end);
    for(int y=0;y<p.h;++y) for(int x=0;x<p.w;++x) {
        const int value=p.at(x,y)+base_predict(p,x,y);
        check(std::abs(value)<=4095,"invalid low band");
        p.at(x,y)=int16_t(value);
    }
}
}
void decode8_into(View bytes,uint32_t width,uint32_t rows,unsigned threads,Simd simd,std::span<uint8_t> rgb) {
    const size_t count=checked_count(width,rows);
    check(rgb.size()==count*3,"RGB8 output byte count");
    int w=int(width),h=int(rows);
    const LiftRow kernel=row_kernel(simd);
    const ModelOps model=model_kernel(simd);
    const auto syntax=take(bytes,4);
    check(syntax==0x01325754 || syntax==0x02325754,"invalid tight payload");
    const auto* stripe_end = bytes.data()+bytes.size();
    const bool lanes=syntax==0x02325754;
    Weights weights{};
    for(auto& v:weights) { v=int16_t(take(bytes,2)); check(std::abs(int(v))<=512,"invalid luma weights"); }
    std::array<uint32_t,21> sizes;
    std::array<View,21> parts;
    for(auto& size:sizes) size=take(bytes,4);
    for(size_t i=0;i<parts.size();++i) {
        check(bytes.size()>=sizes[i],"truncated tight band");
        parts[i]=bytes.first(sizes[i]); bytes=bytes.subspan(sizes[i]);
    }
    check(bytes.empty(),"trailing tight data");
    std::array<Level,3> levels;
    parallel(3,threads,[&](unsigned c) {
        levels[c]=Level(w,h);
        Level coarse(levels[c].low.w,levels[c].low.h);
        decode_low(parts[7*c],coarse.low,model,lanes,stripe_end);
        for(int dir=0;dir<3;++dir) {
            auto& band=coarse.bands[dir];
            decode_band(parts[7*c+dir+1],band,coarse.low,Sides(band,nullptr,nullptr,&coarse,dir),dir,false,model,lanes,stripe_end);
        }
        [[maybe_unused]] profile::Scope timer(profile::spatial);
        levels[c].low=join(std::move(coarse),kernel);
    });
    std::array<Plane,3> planes;
    Level guide;
    auto read_detail=[&](int c,int dir){
        auto& level=levels[c];
        auto& band=level.bands[dir];
        Sides sides(band,c?&guide:nullptr,c==2?&levels[1]:nullptr,&level,dir);
        decode_band(parts[7*c+4+dir],band,level.low,sides,dir,c!=0,model,lanes,stripe_end);
    };
    for(int dir=0;dir<3;++dir) read_detail(0,dir);
    {
        [[maybe_unused]] profile::Scope timer(profile::spatial);
        planes[0]=Plane(w,h);
        model.luma_inverse(planes[0],levels[0],weights);
        levels[0]=Level{};
        guide=split(planes[0],kernel);
        guide.low=Plane{};
    }
    for(int phase=0;phase<4;++phase) {
        if(phase==0) read_detail(1,0);
        else if(phase==3) read_detail(2,2);
        else parallel(2,threads,[&](unsigned i){ read_detail(1+int(i),phase-int(i)); });
    }
    parallel(2,threads,[&](unsigned i){
        [[maybe_unused]] profile::Scope timer(profile::spatial);
        planes[i+1]=join(std::move(levels[i+1]),kernel);
    });
    [[maybe_unused]] profile::Scope timer(profile::color);
    model.merge_rgb(planes[0].v.data(),planes[1].v.data(),planes[2].v.data(),count,rgb.data());
}

std::vector<uint8_t> decode8(View bytes,uint32_t width,uint32_t rows,unsigned threads,Simd simd) {
    Bytes rgb(checked_count(width,rows)*3);
    decode8_into(bytes,width,rows,threads,simd,rgb);
    return rgb;
}
}
