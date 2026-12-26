// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "regression.hpp"
#include "blocks.hpp"
namespace rw {
constexpr unsigned laneWidth=256;
inline bool lane_shape(const Shape&s){return s.bayer && s.w%(laneWidth*8)==0;}

struct Lane8{
    __m256i v;
    Lane8()=default;Lane8(__m256i a):v(a){} Lane8(int a):v(_mm256_set1_epi32(a)){}
    friend Lane8 operator+(Lane8 a,Lane8 b){return _mm256_add_epi32(a.v,b.v);}
    friend Lane8 operator-(Lane8 a,Lane8 b){return _mm256_sub_epi32(a.v,b.v);}
    friend Lane8 operator*(Lane8 a,Lane8 b){return _mm256_mullo_epi32(a.v,b.v);}
    friend Lane8 min8(Lane8 a,Lane8 b){return _mm256_min_epi32(a.v,b.v);}
    friend Lane8 max8(Lane8 a,Lane8 b){return _mm256_max_epi32(a.v,b.v);}
};
// Rotate eight adjacent sample positions into eight contiguous tile rows.
inline void store_tile_rows(const Lane8* raw,uint16_t* out,unsigned pitch){
    __m256i a[8],b[8];
    for(int j=0;j<4;++j){
        a[2*j]=_mm256_unpacklo_epi32(raw[2*j].v,raw[2*j+1].v);
        a[2*j+1]=_mm256_unpackhi_epi32(raw[2*j].v,raw[2*j+1].v);
    }
    for(int j=0;j<2;++j)for(int k=0;k<2;++k){
        b[4*j+2*k]=_mm256_unpacklo_epi64(a[4*j+k],a[4*j+k+2]);
        b[4*j+2*k+1]=_mm256_unpackhi_epi64(a[4*j+k],a[4*j+k+2]);
    }
    for(int j=0;j<4;++j){
        auto lo=_mm_packus_epi32(_mm256_castsi256_si128(b[j]),_mm256_castsi256_si128(b[4+j]));
        auto hi=_mm_packus_epi32(_mm256_extracti128_si256(b[j],1),_mm256_extracti128_si256(b[4+j],1));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+j*pitch),lo);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+(j+4)*pitch),hi);
    }
}
inline Words lane_read(const Shape&s,View input){
    need(lane_shape(s),"unsupported eight-tile layout");unsigned tiles=s.w/laneWidth;
    Cursor c{input};auto bytes=c.i();auto packed=expand(c.take(bytes),size_t(tiles)*4*FEATURES*2);
    Cursor coeffInput{packed};std::vector<Coeff> coeff(4*tiles);for(auto&co:coeff)for(auto&k:co)k=int16_t(coeffInput.h());
    size_t n=size_t(s.w)*s.h,tileSize=laneWidth*s.h;auto errors=block_read(input.subspan(c.pos),n);Words out(n);
    std::vector<Lane8> raw(tileSize),v(tileSize),guide(tileSize);
    for(unsigned tile=0;tile<tiles;tile+=8){
        Lane8 co[4][FEATURES];for(unsigned ph=0;ph<4;ph++)for(unsigned k=0;k<FEATURES;k++){
            alignas(32) int lanes[8];for(int j=0;j<8;j++)lanes[j]=coeff[4*(tile+j)+ph][k];
            co[ph][k]=_mm256_load_si256(reinterpret_cast<const __m256i*>(lanes));
        }
        std::fill(guide.begin(),guide.end(),Lane8(0));size_t event=0;
        for(unsigned pass=0;pass<2;pass++){
            if(pass){
                for(unsigned y=0;y<s.h;y++)for(unsigned x=s.cfa[(y&1)*2]==1?1:0;x<laneWidth;x+=2){
                    size_t at=size_t(y)*laneWidth+x;Lane8 sum(0);unsigned neighbors=0;
                    if(x){sum=sum+raw[at-1];neighbors++;}if(x+1<laneWidth){sum=sum+raw[at+1];neighbors++;}
                    if(y){sum=sum+raw[at-laneWidth];neighbors++;}if(y+1<s.h){sum=sum+raw[at+laneWidth];neighbors++;}
                    if(neighbors==4)guide[at]=_mm256_srli_epi32((sum+Lane8(2)).v,2);
                    else{alignas(32) int u[8];_mm256_store_si256(reinterpret_cast<__m256i*>(u),sum.v);
                        for(auto&k:u)k=neighbors?(k+int(neighbors)/2)/int(neighbors):0;
                        guide[at]=_mm256_load_si256(reinterpret_cast<const __m256i*>(u));}
                }
            }
            for(unsigned y=0;y<s.h;y++){
                unsigned parity=((s.cfa[(y&1)*2]==1)==(pass!=0)),ph=s.phase(parity,y,0);auto k=co[ph];
                for(unsigned x=parity;x<laneWidth;x+=2){
                    size_t i=size_t(y)*laneWidth+x;constexpr int dy=2*laneWidth;
                    Lane8 left=x>=2?v[i-2]:(y>=2?v[i-dy]:Lane8(0)),up=y>=2?v[i-dy]:left;
                    Lane8 ul=x>=2&&y>=2?v[i-dy-2]:up,ur=x+2<laneWidth&&y>=2?v[i-dy+2]:up;
                    Lane8 l2=x>=4?v[i-4]:left,u2=y>=4?v[i-2*dy]:up;
                    Lane8 target=left+up-min8(max8(left,up),max8(min8(left,up),ul));
                    Lane8 n1,n2;if(pass){n1=x>=2?guide[i]-guide[i-2]:Lane8(0);n2=y>=2?guide[i]-guide[i-dy]:Lane8(0);}
                    else{n1=(y&&x?raw[i-laneWidth-1]:up)-target;n2=(y&&x+1<laneWidth?raw[i-laneWidth+1]:up)-target;}
                    Lane8 adj=Lane8(128)+k[8]*Lane8(16)+k[0]*(left-target)+k[1]*(up-target)+k[2]*(ul-target)+k[3]*(ur-target)+
                        k[4]*(l2-target)+k[5]*(u2-target)+k[6]*n1+k[7]*n2;
                    Lane8 pred=min8(Lane8(65535),max8(Lane8(0),guide[i]+target+Lane8(_mm256_srai_epi32(adj.v,8))));
                    alignas(32) int lanes[8];for(int j=0;j<8;j++)lanes[j]=unfold(errors[(tile+j)*tileSize+event]);event++;
                    Lane8 value=_mm256_and_si256((pred+Lane8(_mm256_load_si256(reinterpret_cast<const __m256i*>(lanes)))).v,_mm256_set1_epi32(65535));
                    need(!_mm256_movemask_epi8(_mm256_cmpgt_epi32(value.v,_mm256_set1_epi32(4095))),"lane rank exceeds 12-bit bound");
                    raw[i]=value;v[i]=value-guide[i];
                }
            }
        }
        for(unsigned y=0;y<s.h;y++)for(unsigned x=0;x<laneWidth;x+=8)
            store_tile_rows(raw.data()+size_t(y)*laneWidth+x,
                            out.data()+size_t(y)*s.w+tile*laneWidth+x,laneWidth);
    }
    return out;
}
}
