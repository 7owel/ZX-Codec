// SPDX-License-Identifier: Apache-2.0
#include "../../tile/profile.hpp"
#include "w102_band.hpp"
#include "zxi8.hpp"
#include "zstd.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace zxw102 {
namespace {
using zx8::Byte;
using View=std::span<const Byte>;
void need(bool ok) { if (!ok) throw std::runtime_error("Invalid ZXI tile image."); }
struct Cursor {
    View rest;
    View take(size_t n) { need(n<=rest.size()); auto v=rest.first(n); rest=rest.subspan(n); return v; }
    unsigned word() { const auto b=take(4); return b[0] | unsigned(b[1])<<8 | unsigned(b[2])<<16 | unsigned(b[3])<<24; }
    bool starts(const char* s) const { return rest.size()>=4 && !memcmp(rest.data(),s,4); }
    void tag(const char* s) { need(starts(s)); take(4); }
};
struct Tile { View bytes; unsigned x,y,w,h; };
constexpr unsigned scale=4096, min_state=1<<23;

void scalar_context(const Byte* a,unsigned width,unsigned plane,Byte* out) {
    constexpr unsigned t[3][3]={{6,1,20},{3,0,9},{4,0,10}};
    auto mag=[](Byte v){ return std::min(unsigned(v),256u-v); };
    for (unsigned x=0;x<width;++x) {
        const auto left=x?mag(a[x-1]):0, top=mag(a[x]), right=x+1<width?mag(a[x+1]):0;
        const unsigned sum=left+top+right;
        out[x]=Byte(sum>t[plane][0] ? 2+(sum>t[plane][2]) : (std::max({left,top,right})>t[plane][1]));
    }
}

struct DContext {
    ZSTD_DCtx* ctx=nullptr;
    ~DContext(){ZSTD_freeDCtx(ctx);}
};
void decode(const Tile& job, Byte* dst, size_t stride, unsigned x0,unsigned y0,
            unsigned x1,unsigned y1,bool simd) {
    zxperf::Timer timer;
    Cursor c{job.bytes};
    c.tag("Z8MP"); need(c.word()==job.w && c.word()==job.h && c.word()==0 && c.word()==84);
    const auto payload=c.word(); need(payload==c.rest.size());
    const auto flag=c.take(1)[0];
    auto table=c.take(c.word());
    std::array<Byte,6144> frequencies;
    DContext dc;
    if (flag==1) {
        dc.ctx=ZSTD_createDCtx();
        need(dc.ctx && ZSTD_findFrameCompressedSize(table.data(),table.size())==table.size() &&
             ZSTD_decompressDCtx(dc.ctx,frequencies.data(),frequencies.size(),table.data(),table.size())==frequencies.size());
        table=frequencies;
    } else need(flag==0 && table.size()==frequencies.size());
    // One cache lookup supplies the symbol, interval origin and frequency.
    std::vector<uint32_t> model(12*scale);
    for (unsigned k=0;k<12;++k) {
        unsigned start=0;
        for (unsigned s=0;s<256;++s) {
            const size_t at=2*(256*k+s);
            const unsigned count=table[at] | unsigned(table[at+1])<<8;
            need(start+count<=scale);
            if (!count) continue;
            for(unsigned offset=0;offset<count;++offset)
                model[k*scale+start+offset]=s | offset<<8 | (count-1)<<20;
            start+=count;
        }
        need(start==scale);
    }
    timer.next(zxperf::Frequency);
    unsigned lane[4];
    for (auto& v:lane) { v=c.word(); need(v>=min_state && v<0x80000000u); }
    const size_t area=size_t(job.w)*job.h;
    std::vector<Byte> planes;
    planes.resize(3*area);
    if(auto* state = zxperf::profiles.peek(); state && state->current)
        state->kernel_bytes=planes.capacity()+model.capacity()*sizeof(model[0])+sizeof(frequencies)+512+(dc.ctx?ZSTD_sizeof_DCtx(dc.ctx):0);
    const Byte* p=c.rest.data(); const auto* end=p+c.rest.size();
    std::array<Byte,512> ctx{};
    for (unsigned plane=0;plane<3;++plane) {
        const auto* base=model.data()+plane*4*scale;
        auto* band=planes.data()+plane*area;
        for (unsigned y=0;y<job.h;++y) {
            auto* row=band+y*job.w;
            if (!y) std::fill_n(ctx.data(),job.w,Byte{});
            else if (simd) zx8::context_avx2(row-job.w,job.w,plane,ctx.data());
            else scalar_context(row-job.w,job.w,plane,ctx.data());
            const size_t first=size_t(plane)*area+y*job.w;
            auto symbol=[&](unsigned x,unsigned& state) {
                const unsigned slot=state&4095, e=base[size_t(ctx[x])*scale+slot];
                row[x]=Byte(e);
                state=((e>>20)+1)*(state>>12)+((e>>8)&4095);
                if (state<min_state) {
                    need(p<end); state=(state<<8)|*p++;
                    if (state<min_state) { need(p<end); state=(state<<8)|*p++; }
                }
            };
            unsigned x=0;
            while (x<job.w && ((first+x)&3)) { symbol(x,lane[(first+x)&3]); ++x; }
            for (;x+4<=job.w;x+=4) {
                unsigned entries[4];
                for(unsigned j=0;j<4;++j) entries[j]=base[(unsigned(ctx[x+j])<<12)+(lane[j]&4095)];
                for(unsigned j=0;j<4;++j) {
                    const unsigned e=entries[j];
                    row[x+j]=Byte(e);
                    lane[j]=((e>>20)+1)*(lane[j]>>12)+((e>>8)&4095);
                }
                // At most two bytes per lane. A single range test covers the common loop.
                if(end-p>=8){
                    for(unsigned j=0;j<4;++j) {
                        unsigned v=lane[j];
                        const unsigned small=v<min_state;
                        unsigned fed=(v<<8)|*p;
                        p+=small;
                        v=small?fed:v;
                        if(v<min_state) v=(v<<8)|*p++;
                        lane[j]=v;
                    }
                }else{
                    for(auto& v:lane) while(v<min_state){need(p<end);v=(v<<8)|*p++;}
                }
            }
            for (;x<job.w;++x) symbol(x,lane[(first+x)&3]);
        }
    }
    need(p==end);
    for (auto v:lane) need(v==min_state);
    timer.next(zxperf::Entropy);
    for (unsigned plane=0;plane<3;++plane) {
        auto* band=planes.data()+plane*area;
        for (unsigned x=1;x<x1;++x) band[x]+=band[x-1];
        if(simd){med_rows(band,job.w,x1,y1);continue;}
        for (unsigned y=1;y<y1;++y) {
            auto* row=band+y*job.w;
            const auto* north=row-job.w;
            int left=row[0];
            for (unsigned x=1;x<x1;++x) {
                const int top=north[x], nw=north[x-1];
                const int prediction=left+top-std::clamp(left,std::min(nw,top),std::max(nw,top));
                row[x]=Byte(row[x]+prediction); left=row[x];
            }
        }
    }
    timer.next(zxperf::Predict);
    const auto* g=planes.data(); const auto* dr=g+area; const auto* db=dr+area;
    for(unsigned y=y0;y<y1;++y){
        const size_t at=size_t(y)*job.w+x0;
        Byte* target=dst+size_t(y-y0)*stride;
        if(simd) rgb_avx2(g+at,dr+at,db+at,target,x1-x0);
        else for(unsigned x=0;x<x1-x0;++x){
            const auto i=at+x;
            const Byte red=Byte(g[i]+dr[i]-128);
            target[3*x]=red;target[3*x+1]=g[i];target[3*x+2]=Byte((red+g[i])/2+db[i]-128);
        }
    }
    timer.next(zxperf::Output);
}
}
void decode_band(View bytes,unsigned w,unsigned rows,std::span<Byte> pixels) {
    need(w && rows && rows<=512 && pixels.size()==size_t(w)*rows*3);
    Cursor c{bytes};
    const bool simd=zx8::has_avx2();

    for (unsigned x=0;x<w;x+=512) {
        need(c.rest.size()>=24);
        auto length=Cursor{c.rest.subspan(20)}; const auto size=length.word();
        Tile tile{c.take(24+size_t(size)),x,0,std::min(512u,w-x),rows};
        decode(tile,pixels.data()+3*x,size_t(w)*3,0,0,tile.w,rows,simd);
    }
    need(c.rest.empty());
}
void decode_tile(View bytes,unsigned w,unsigned h,std::span<Byte> pixels) {
    need(w && w<=512 && h && h<=512 && pixels.size()==size_t(w)*h*3);
    decode({bytes,0,0,w,h},pixels.data(),size_t(w)*3,0,0,w,h,zx8::has_avx2());
}
void decode_roi(View bytes,unsigned w,unsigned h,unsigned x0,unsigned y0,unsigned x1,unsigned y1,
                Byte* dst,size_t stride){
    need(w && w<=512 && h && h<=512 && x0<x1 && x1<=w && y0<y1 && y1<=h);
    decode({bytes,0,0,w,h},dst,stride,x0,y0,x1,y1,zx8::has_avx2());
}
}
