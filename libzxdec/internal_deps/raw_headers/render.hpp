// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "reader.hpp"
namespace rw {
inline int reflect(int x,int n){if(n<=1)return 0;while(x<0||x>=n)x=x<0?-x:2*n-2-x;return x;}
struct Geometry{
    unsigned w,h,orientation;
    unsigned width()const{return orientation>=5?h:w;}
    unsigned height()const{return orientation>=5?w:h;}
    size_t offset(unsigned x,unsigned y)const{
        unsigned a=x,b=y;
        switch(orientation){
        case 2:a=w-1-x;break;case 3:a=w-1-x;b=h-1-y;break;case 4:b=h-1-y;break;
        case 5:a=y;b=x;break;case 6:a=h-1-y;b=x;break;case 7:a=h-1-y;b=w-1-x;break;case 8:a=y;b=w-1-x;break;
        }
        return 3*(size_t(b)*width()+a);
    }
    void copy_oriented(const Byte*band,unsigned y0,unsigned rows,Byte*out)const{
        if(orientation==1){std::memcpy(out+size_t(y0)*w*3,band,size_t(rows)*w*3);return;}
        if(orientation>=5){
            const bool reverse_y=orientation==6||orientation==7,reverse_x=orientation>=7;
            const unsigned col=reverse_y?h-y0-rows:y0;
            auto dst=[&](unsigned x,unsigned j){return out+3*(size_t(reverse_x?w-1-x:x)*h+col+j);};
            auto src=[&](unsigned x,unsigned j){return band+3*(size_t(reverse_y?rows-1-j:j)*w+x);};
            const auto expand=_mm_setr_epi8(0,1,2,-1,3,4,5,-1,6,7,8,-1,9,10,11,-1);
            const auto shrink=_mm_setr_epi8(0,1,2,4,5,6,8,9,10,12,13,14,-1,-1,-1,-1);
            unsigned x=0;
            for(;x+4<=w;x+=4){
                unsigned j=0;
                for(;j+4<=rows;j+=4){
                    __m128 row[4];
                    for(unsigned k=0;k<4;++k){__m128i four{};std::memcpy(&four,src(x,j+k),12);
                        row[k]=_mm_castsi128_ps(_mm_shuffle_epi8(four,expand));}
                    _MM_TRANSPOSE4_PS(row[0],row[1],row[2],row[3]);
                    for(unsigned k=0;k<4;++k){auto four=_mm_shuffle_epi8(_mm_castps_si128(row[k]),shrink);
                        std::memcpy(dst(x+k,j),&four,12);}
                }
                for(;j<rows;++j)for(unsigned k=0;k<4;++k)std::memcpy(dst(x+k,j),src(x+k,j),3);
            }
            for(;x<w;++x)for(unsigned j=0;j<rows;++j)std::memcpy(dst(x,j),src(x,j),3);
        }else for(unsigned j=0;j<rows;j++)for(unsigned x=0;x<w;x++)
            std::memcpy(out+offset(x,y0+j),band+3*(size_t(j)*w+x),3);
    }
    void copy_oriented_f32(const float* band,unsigned y0,unsigned rows,float* out)const{
        if(orientation==1){std::memcpy(out+size_t(y0)*w*3,band,size_t(rows)*w*3*sizeof(float));return;}
        for(unsigned j=0;j<rows;++j)for(unsigned x=0;x<w;++x)
            std::memcpy(out+offset(x,y0+j),band+3*(size_t(j)*w+x),3*sizeof(float));
    }
};
inline Geometry geometry(const Shape&s,const Profile&p,bool full){
    need(s.bayer&&s.w>=2&&s.h>=2&&p.valid,"preview requires calibrated rectangular RGB Bayer");
    return {full?s.w:(s.w+1)/2,full?s.h:(s.h+1)/2,p.orientation};
}
struct Display{
    static const std::array<int,8192>& lut(){
        const auto& table=::zx_host::constant([](){std::array<int,8192> t{};
            for(int i=0;i<8192;i++){double x=i/8191.;t[i]=int(std::lround(255*(x<=.0031308?12.92*x:1.055*std::pow(x,1./2.4)-.055)));}return t;});
        return table;
    }
    __m256 m[9],black[4],scale[4],limit[3];unsigned red,blue,green[2];const int*table;
    Display(const Shape&s,const Profile&p):table(lut().data()){
        for(int i=0;i<3;++i)limit[i]=_mm256_set1_ps(p.neutral[i]);
        unsigned g=0;for(int i=0;i<4;i++){
            if(s.cfa[i]==0)red=i;else if(s.cfa[i]==2)blue=i;else green[g++]=i;
            black[i]=_mm256_set1_ps(p.black[i]);scale[i]=_mm256_set1_ps(1.f/(p.white[i]-p.black[i]));
        }for(int i=0;i<9;i++)m[i]=_mm256_set1_ps(p.matrix[i]);
    }
    __m256 normalized(__m256 v,int phase)const{
        return _mm256_mul_ps(_mm256_max_ps(_mm256_setzero_ps(),_mm256_sub_ps(v,black[phase])),scale[phase]);
    }
    // Smoothly roll clipped Bayer samples onto the camera white point BEFORE
    // the WB/color matrix and EV cache. Preserve midtones and single-color lights.
    void highlights(__m256& r,__m256& g,__m256& b)const{
        const auto zero=_mm256_setzero_ps(),one=_mm256_set1_ps(1.f);
        // Avoid reducing brightness of a single saturated primary. Use the
        // fraction of the common white point reached by all three channels.
        auto peak=_mm256_max_ps(r,_mm256_max_ps(g,b));
        auto t=_mm256_min_ps(one,_mm256_max_ps(zero,
            _mm256_mul_ps(_mm256_sub_ps(peak,_mm256_set1_ps(.90f)),_mm256_set1_ps(10.f))));
        t=_mm256_mul_ps(_mm256_mul_ps(t,t),_mm256_sub_ps(_mm256_set1_ps(3.f),_mm256_add_ps(t,t)));
        const auto floor=_mm256_min_ps(_mm256_div_ps(r,limit[0]),
            _mm256_min_ps(_mm256_div_ps(g,limit[1]),_mm256_div_ps(b,limit[2])));
        t=_mm256_mul_ps(t,_mm256_min_ps(one,_mm256_max_ps(zero,
            _mm256_mul_ps(_mm256_sub_ps(floor,_mm256_set1_ps(.5f)),_mm256_set1_ps(2.f)))));
        auto roll=[&](__m256 v,int c){
            auto clipped=_mm256_min_ps(v,limit[c]);
            return _mm256_add_ps(v,_mm256_mul_ps(t,_mm256_sub_ps(clipped,v)));
        };
        r=roll(r,0);g=roll(g,1);b=roll(b,2);
    }
    inline void rgb(__m256 r,__m256 g,__m256 b,Byte*dst,unsigned n=8)const{
        highlights(r,g,b);
        __m256i val[3];const auto zero=_mm256_setzero_ps(),one=_mm256_set1_ps(1),extent=_mm256_set1_ps(8191);
        for(int c=0;c<3;c++){
            auto linear=_mm256_add_ps(_mm256_mul_ps(r,m[c*3]),_mm256_add_ps(_mm256_mul_ps(g,m[c*3+1]),_mm256_mul_ps(b,m[c*3+2])));
            auto ix=_mm256_cvtps_epi32(_mm256_mul_ps(extent,_mm256_min_ps(one,_mm256_max_ps(zero,linear))));
            val[c]=_mm256_i32gather_epi32(table,ix,4);
        }
        auto packed=_mm256_or_si256(val[0],_mm256_or_si256(_mm256_slli_epi32(val[1],8),_mm256_slli_epi32(val[2],16)));
        auto sh=_mm_setr_epi8(0,1,2,4,5,6,8,9,10,12,13,14,-1,-1,-1,-1);
        auto a=_mm_shuffle_epi8(_mm256_castsi256_si128(packed),sh),b1=_mm_shuffle_epi8(_mm256_extracti128_si256(packed,1),sh);
        Byte temp[24];Byte *p=n==8?dst:temp;
        _mm_storel_epi64(reinterpret_cast<__m128i*>(p),a);uint32_t high=_mm_extract_epi32(a,2);std::memcpy(p+8,&high,4);
        _mm_storel_epi64(reinterpret_cast<__m128i*>(p+12),b1);high=_mm_extract_epi32(b1,2);std::memcpy(p+20,&high,4);
        if(n!=8)std::memcpy(dst,temp,n*3);
    }
    inline void linear_rgb(__m256 r,__m256 g,__m256 b,float*dst,unsigned n=8)const{
        highlights(r,g,b);
        alignas(32) float ch[3][8];
        for(int c=0;c<3;c++){
            auto linear=_mm256_add_ps(_mm256_mul_ps(r,m[c*3]),_mm256_add_ps(_mm256_mul_ps(g,m[c*3+1]),_mm256_mul_ps(b,m[c*3+2])));
            _mm256_store_ps(ch[c],linear);
        }
        for(unsigned k=0;k<n;++k){
            dst[k*3+0]=ch[0][k];dst[k*3+1]=ch[1][k];dst[k*3+2]=ch[2][k];
        }
    }
};
template<unsigned red> inline void half_band_for(const uint16_t*rows,unsigned w,unsigned h,const Display&disp,Byte*out){
    constexpr unsigned blue=3-red,green0=(red==0||red==3)?1:0,green1=3-green0;
    unsigned ow=(w+1)/2;
    for(unsigned y=0;y<h;y+=2){
        const auto *a=rows+size_t(y)*w,*b=rows+size_t(y+1<h?y+1:(y?y-1:0))*w;
        auto* dest=out+3*size_t(y/2)*ow;
        auto block=[&](const uint16_t* pa,const uint16_t* pb,Byte* dst,unsigned n){
            auto unpack=[&](const uint16_t*p,int phase,__m256*four){
                auto raw=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
                four[phase]=disp.normalized(_mm256_cvtepi32_ps(_mm256_and_si256(raw,_mm256_set1_epi32(65535))),phase);
                four[phase+1]=disp.normalized(_mm256_cvtepi32_ps(_mm256_srli_epi32(raw,16)),phase+1);
            };
            __m256 four[4];unpack(pa,0,four);unpack(pb,2,four);
            auto g=_mm256_mul_ps(_mm256_add_ps(four[green0],four[green1]),_mm256_set1_ps(.5f));
            disp.rgb(four[red],g,four[blue],dst,n);
        };
        unsigned x=0;
        for(;x+16<=w;x+=16)block(a+x,b+x,dest+3*(x/2),8);
        if(x<w){
            uint16_t tail[32];
            for(unsigned k=0;k<16;k++){
                unsigned xx=unsigned(reflect(int(x+k),int(w)));tail[k]=a[xx];tail[16+k]=b[xx];
            }
            block(tail,tail+16,dest+3*(x/2),(w-x+1)/2);
        }
    }
}
inline void half_band(const uint16_t*rows,unsigned w,unsigned h,const Display&disp,Byte*out){
    switch(disp.red){
        case 0:half_band_for<0>(rows,w,h,disp,out);break;
        case 1:half_band_for<1>(rows,w,h,disp,out);break;
        case 2:half_band_for<2>(rows,w,h,disp,out);break;
        case 3:half_band_for<3>(rows,w,h,disp,out);break;
    }
}
template<class Fill> inline void half_preview(const Shape&s,const Profile&p,Byte*out,unsigned threads,unsigned bandRows,Fill fill){
    auto geo=geometry(s,p,false);Display disp(s,p);
    unsigned bands=ceildiv(s.h,bandRows),workers=std::min(threads,bands);
    parallel(workers,workers,[&](size_t worker){
      Words scratch;Bytes rotated;
      for(size_t i=bands*worker/workers;i<bands*(worker+1)/workers;++i){
        unsigned y=unsigned(i)*bandRows,h=std::min(bandRows,s.h-y);
        const uint16_t*src=fill(i,scratch);
        // On an odd-height final one-row band use the preceding same-frame row to retain the other CFA phase.
        if(h==1&&y){Words before;const uint16_t*prev=fill(i-1,before);Words pair(2ull*s.w);
            std::copy_n(src,s.w,pair.data());std::copy_n(prev+size_t(bandRows-1)*s.w,s.w,pair.data()+s.w);
            scratch=std::move(pair);src=scratch.data();h=2;}
        Byte*dst=out+size_t(y/2)*geo.w*3;
        if(geo.orientation!=1){rotated.resize(size_t((h+1)/2)*geo.w*3);dst=rotated.data();}
        half_band(src,s.w,h,disp,dst);if(!rotated.empty())geo.copy_oriented(dst,y/2,(h+1)/2,out);
      }
    });
}
struct Float8 {
    __m256 v;
    Float8(__m256 x):v(x){}
    operator __m256()const{return v;}
    friend Float8 operator+(Float8 a,Float8 b){return _mm256_add_ps(a.v,b.v);}
    friend Float8 operator-(Float8 a,Float8 b){return _mm256_sub_ps(a.v,b.v);}
    friend Float8 operator*(Float8 a,Float8 b){return _mm256_mul_ps(a.v,b.v);}
};
inline void malvar(const Shape&s,const Profile&p,const uint16_t*raw,Byte*out,unsigned threads){
    auto geo=geometry(s,p,true);Display disp(s,p);
    size_t stride=size_t(s.w)+12;
    std::unique_ptr<float[]> plane(new float[stride*s.h]);
    parallel(s.h,threads,[&](size_t y){
        float *row=plane.get()+y*stride+2;auto src=raw+y*s.w;unsigned even=unsigned(y&1)*2,odd=even+1;
        const auto sub=_mm256_blend_ps(disp.black[even],disp.black[odd],0xaa),mulv=_mm256_blend_ps(disp.scale[even],disp.scale[odd],0xaa);
        unsigned x=0;for(;x+8<=s.w;x+=8){
            auto v=_mm256_cvtepi32_ps(_mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+x))));
            _mm256_storeu_ps(row+x,_mm256_mul_ps(mulv,_mm256_max_ps(_mm256_setzero_ps(),_mm256_sub_ps(v,sub))));
        }
        for(;x<s.w;x++){auto k=even+(x&1);row[x]=std::max(0.f,src[x]-p.black[k])/(p.white[k]-p.black[k]);}
        row[-2]=row[reflect(-2,s.w)];row[-1]=row[reflect(-1,s.w)];
        for(unsigned k=0;k<10;k++)row[s.w+k]=row[reflect(int(s.w+k),s.w)];
    });
    parallel(ceildiv(s.h,32),threads,[&](size_t band){
        unsigned y0=unsigned(band)*32,rows=std::min(32u,s.h-y0);Bytes rotated;
        Byte*dest=out+size_t(y0)*s.w*3;if(geo.orientation!=1){rotated.resize(size_t(s.w)*rows*3);dest=rotated.data();}
        for(unsigned y=y0;y<y0+rows;y++){
            const float*r[5];for(int j=-2;j<=2;j++)r[j+2]=plane.get()+stride*reflect(int(y)+j,s.h)+2;
            for(unsigned x=0;x<s.w;x+=8){
                auto v=[&](int dy,int dx){return Float8(_mm256_loadu_ps(r[dy+2]+x+dx));};
                auto C=v(0,0),H=v(0,-1)+v(0,1),V=v(-1,0)+v(1,0),H2=v(0,-2)+v(0,2),V2=v(-2,0)+v(2,0);
                auto D=v(-1,-1)+v(-1,1)+v(1,-1)+v(1,1);
                auto k=[](float c){return Float8(_mm256_set1_ps(c));};
                const Float8 e=k(.125f),h=k(.5f);
                auto atGx=e*(k(5)*C+k(4)*H-H2-D+h*V2);
                auto atGy=e*(k(5)*C+k(4)*V-V2-D+h*H2);
                auto G=e*(k(4)*C+k(2)*(H+V)-H2-V2);
                auto O=e*(k(6)*C+k(2)*D-k(1.5f)*(H2+V2));
                auto first=s.cfa[(y&1)*2],other=s.cfa[(y&1)*2+1];bool greenFirst=first==1,redRow=first==0||other==0;
                auto atRed=redRow?C:O,atBlue=redRow?O:C,rGreen=redRow?atGx:atGy,bGreen=redRow?atGy:atGx;
                auto R=greenFirst?_mm256_blend_ps(rGreen,atRed,0xaa):_mm256_blend_ps(atRed,rGreen,0xaa);
                auto B=greenFirst?_mm256_blend_ps(bGreen,atBlue,0xaa):_mm256_blend_ps(atBlue,bGreen,0xaa);
                auto gr=greenFirst?_mm256_blend_ps(C,G,0xaa):_mm256_blend_ps(G,C,0xaa);
                disp.rgb(R,gr,B,dest+3*(size_t(y-y0)*s.w+x),std::min(8u,s.w-x));
            }
        }if(!rotated.empty())geo.copy_oriented(dest,y0,rows,out);
    });
}
inline void render(const Shape&s,const Profile&p,const uint16_t*raw,bool full,Byte*out,unsigned threads){
    Words linear;
    if(!p.linearization.empty()){
        linear.assign(raw,raw+sample_count(s.w,s.h,s.ch));
        p.linearize(linear);
        raw=linear.data();
    }
    if(full){malvar(s,p,raw,out,threads);return;}
    half_preview(s,p,out,threads,32,[&](size_t i,Words&){return raw+i*32*s.w;});
}
inline void decode_preview(const Archive&ar,const Profile&p,bool full,Byte*out,unsigned threads){
    ar.preflight();
    if(full){
        auto raw=ar.pixels(threads);
        p.linearize(raw);
        malvar(ar.h.shape,p,raw.data(),out,threads);
        return;
    }
    half_preview(ar.h.shape,p,out,threads,ar.h.strip,[&](size_t i,Words&tmp){
        auto s=band(ar.h,i);
        tmp.resize(size_t(s.w)*s.h);
        ar.strip(i,tmp.data());
        p.linearize(tmp);
        return tmp.data();
    });
}
template<unsigned red> inline void half_band_linear_for(const uint16_t*rows,unsigned w,unsigned h,const Display&disp,float*out){
    constexpr unsigned blue=3-red,green0=(red==0||red==3)?1:0,green1=3-green0;
    unsigned ow=(w+1)/2;
    for(unsigned y=0;y<h;y+=2){
        const auto *a=rows+size_t(y)*w,*b=rows+size_t(y+1<h?y+1:(y?y-1:0))*w;
        auto* dest=out+3*size_t(y/2)*ow;
        auto block=[&](const uint16_t* pa,const uint16_t* pb,float* dst,unsigned n){
            auto unpack=[&](const uint16_t*p,int phase,__m256*four){
                auto raw=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
                four[phase]=disp.normalized(_mm256_cvtepi32_ps(_mm256_and_si256(raw,_mm256_set1_epi32(65535))),phase);
                four[phase+1]=disp.normalized(_mm256_cvtepi32_ps(_mm256_srli_epi32(raw,16)),phase+1);
            };
            __m256 four[4];unpack(pa,0,four);unpack(pb,2,four);
            auto g=_mm256_mul_ps(_mm256_add_ps(four[green0],four[green1]),_mm256_set1_ps(.5f));
            disp.linear_rgb(four[red],g,four[blue],dst,n);
        };
        unsigned x=0;
        for(;x+16<=w;x+=16)block(a+x,b+x,dest+3*(x/2),8);
        if(x<w){
            uint16_t tail[32];
            for(unsigned k=0;k<16;k++){
                unsigned xx=unsigned(reflect(int(x+k),int(w)));tail[k]=a[xx];tail[16+k]=b[xx];
            }
            block(tail,tail+16,dest+3*(x/2),(w-x+1)/2);
        }
    }
}
inline void half_band_linear(const uint16_t*rows,unsigned w,unsigned h,const Display&disp,float*out){
    switch(disp.red){
        case 0:half_band_linear_for<0>(rows,w,h,disp,out);break;
        case 1:half_band_linear_for<1>(rows,w,h,disp,out);break;
        case 2:half_band_linear_for<2>(rows,w,h,disp,out);break;
        case 3:half_band_linear_for<3>(rows,w,h,disp,out);break;
    }
}
template<class Fill> inline void half_preview_linear(const Shape&s,const Profile&p,float*out,unsigned threads,unsigned bandRows,Fill fill){
    auto geo=geometry(s,p,false);Display disp(s,p);
    unsigned bands=ceildiv(s.h,bandRows),workers=std::min(threads,bands);
    parallel(workers,workers,[&](size_t worker){
      Words scratch;std::vector<float> rotated;
      for(size_t i=bands*worker/workers;i<bands*(worker+1)/workers;++i){
        unsigned y=unsigned(i)*bandRows,h=std::min(bandRows,s.h-y);
        const uint16_t*src=fill(i,scratch);
        if(h==1&&y){Words before;const uint16_t*prev=fill(i-1,before);Words pair(2ull*s.w);
            std::copy_n(src,s.w,pair.data());std::copy_n(prev+size_t(bandRows-1)*s.w,s.w,pair.data()+s.w);
            scratch=std::move(pair);src=scratch.data();h=2;}
        float*dst=out+size_t(y/2)*geo.w*3;
        if(geo.orientation!=1){rotated.resize(size_t((h+1)/2)*geo.w*3);dst=rotated.data();}
        half_band_linear(src,s.w,h,disp,dst);if(!rotated.empty())geo.copy_oriented_f32(dst,y/2,(h+1)/2,out);
      }
    });
}
inline void malvar_linear(const Shape&s,const Profile&p,const uint16_t*raw,float*out,unsigned threads){
    auto geo=geometry(s,p,true);Display disp(s,p);
    size_t stride=size_t(s.w)+12;
    std::unique_ptr<float[]> plane(new float[stride*s.h]);
    parallel(s.h,threads,[&](size_t y){
        float *row=plane.get()+y*stride+2;auto src=raw+y*s.w;unsigned even=unsigned(y&1)*2,odd=even+1;
        const auto sub=_mm256_blend_ps(disp.black[even],disp.black[odd],0xaa),mulv=_mm256_blend_ps(disp.scale[even],disp.scale[odd],0xaa);
        unsigned x=0;for(;x+8<=s.w;x+=8){
            auto v=_mm256_cvtepi32_ps(_mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+x))));
            _mm256_storeu_ps(row+x,_mm256_mul_ps(mulv,_mm256_max_ps(_mm256_setzero_ps(),_mm256_sub_ps(v,sub))));
        }
        for(;x<s.w;x++){auto k=even+(x&1);row[x]=std::max(0.f,src[x]-p.black[k])/(p.white[k]-p.black[k]);}
        row[-2]=row[reflect(-2,s.w)];row[-1]=row[reflect(-1,s.w)];
        for(unsigned k=0;k<10;k++)row[s.w+k]=row[reflect(int(s.w+k),s.w)];
    });
    parallel(ceildiv(s.h,32),threads,[&](size_t band){
        unsigned y0=unsigned(band)*32,rows=std::min(32u,s.h-y0);std::vector<float> rotated;
        float*dest=out+size_t(y0)*s.w*3;if(geo.orientation!=1){rotated.resize(size_t(s.w)*rows*3);dest=rotated.data();}
        for(unsigned y=y0;y<y0+rows;y++){
            const float*r[5];for(int j=-2;j<=2;j++)r[j+2]=plane.get()+stride*reflect(int(y)+j,s.h)+2;
            for(unsigned x=0;x<s.w;x+=8){
                auto v=[&](int dy,int dx){return Float8(_mm256_loadu_ps(r[dy+2]+x+dx));};
                auto C=v(0,0),H=v(0,-1)+v(0,1),V=v(-1,0)+v(1,0),H2=v(0,-2)+v(0,2),V2=v(-2,0)+v(2,0);
                auto D=v(-1,-1)+v(-1,1)+v(1,-1)+v(1,1);
                auto k=[](float c){return Float8(_mm256_set1_ps(c));};
                const Float8 e=k(.125f),h=k(.5f);
                auto atGx=e*(k(5)*C+k(4)*H-H2-D+h*V2);
                auto atGy=e*(k(5)*C+k(4)*V-V2-D+h*H2);
                auto G=e*(k(4)*C+k(2)*(H+V)-H2-V2);
                auto O=e*(k(6)*C+k(2)*D-k(1.5f)*(H2+V2));
                auto first=s.cfa[(y&1)*2],other=s.cfa[(y&1)*2+1];bool greenFirst=first==1,redRow=first==0||other==0;
                auto atRed=redRow?C:O,atBlue=redRow?O:C,rGreen=redRow?atGx:atGy,bGreen=redRow?atGy:atGx;
                auto R=greenFirst?_mm256_blend_ps(rGreen,atRed,0xaa):_mm256_blend_ps(atRed,rGreen,0xaa);
                auto B=greenFirst?_mm256_blend_ps(bGreen,atBlue,0xaa):_mm256_blend_ps(atBlue,bGreen,0xaa);
                auto gr=greenFirst?_mm256_blend_ps(C,G,0xaa):_mm256_blend_ps(G,C,0xaa);
                disp.linear_rgb(R,gr,B,dest+3*(size_t(y-y0)*s.w+x),std::min(8u,s.w-x));
            }
        }if(!rotated.empty())geo.copy_oriented_f32(dest,y0,rows,out);
    });
}
inline void decode_linear_preview(const Archive&ar,const Profile&p,bool full,float*out,unsigned threads){
    ar.preflight();
    if(full){
        auto raw=ar.pixels(threads);
        p.linearize(raw);
        malvar_linear(ar.h.shape,p,raw.data(),out,threads);
        return;
    }
    half_preview_linear(ar.h.shape,p,out,threads,ar.h.strip,[&](size_t i,Words&tmp){
        auto s=band(ar.h,i);
        tmp.resize(size_t(s.w)*s.h);
        ar.strip(i,tmp.data());
        p.linearize(tmp);
        return tmp.data();
    });
}
inline void linear_rgb_to_srgb(const float*linear,unsigned w,unsigned h,float ev,Byte*out,unsigned threads){
    const float gain=std::exp2(std::isfinite(ev)?std::clamp(ev,-12.f,12.f):0.f);
    const int* table=Display::lut().data();
    const size_t row_floats=size_t(w)*3;
    parallel(h,threads,[&](size_t y){
        const float* src=linear+y*row_floats;
        Byte* dst=out+y*row_floats;
        for(size_t i=0;i<row_floats;++i){
            const float v=src[i]*gain;
            const int ix=v<=0.f?0:(v>=1.f?8191:int(v*8191.f+0.5f));
            dst[i]=Byte(table[ix]);
        }
    });
}
}
