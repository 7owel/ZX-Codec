// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "predict.hpp"
#include <cmath>
namespace rw {
// Quantized local least-squares coefficients are transmitted; decoding is integer only.
constexpr unsigned FEATURES=9, CELL=256;
using Features=std::array<int,FEATURES>;
using Coeff=std::array<int16_t,FEATURES>;

struct Local {
    Shape s;Words &a;std::vector<int> v,guide;Words errors;size_t cells;
    bool split;unsigned anchorGreen;
    std::vector<uint16_t> gains;
    unsigned noise=0;
    
    explicit Local(const Shape&shape,Words&data,bool separated):s(shape),a(data),v(a.size()),guide(a.size()),errors(a.size()),cells(ceildiv(s.w,CELL)),split(separated),anchorGreen(s.cfa[0]==1?0:1){}
    void diagonal_guides(){
        for(unsigned y=1;y<s.h;y+=2)for(unsigned x=1-anchorGreen;x<s.w;x+=2){
            size_t i=size_t(y)*s.w+x;int sum=0,count=0,diagonal[4]={};bool present[4]={};
            for(int j=0;j<4;j++){
                int xx=int(x)+(j&1?1:-1),yy=int(y)+(j&2?1:-1);
                if(xx>=0&&xx<int(s.w)&&yy>=0&&yy<int(s.h)){present[j]=true;diagonal[j]=a[size_t(yy)*s.w+xx];sum+=diagonal[j];count++;}
            }
            int g=count?(sum+count/2)/count:0;
            if(present[0]&&present[1]&&present[2]&&present[3]){
                int d1=std::abs(diagonal[0]-diagonal[3]),d2=std::abs(diagonal[1]-diagonal[2]);
                if(d1*2+2<d2)g=(2*g+diagonal[0]+diagonal[3]+2)/4;
                if(d2*2+2<d1)g=(2*g+diagonal[1]+diagonal[2]+2)/4;
            }guide[i]=g;
        }
    }
    int green(unsigned x,unsigned y)const{
        size_t i=size_t(y)*s.w+x;int sum=0,num=0;
        if(x){sum+=a[i-1];num++;}if(x+1<s.w){sum+=a[i+1];num++;}
        if(y){sum+=a[i-s.w];num++;}if(y+1<s.h){sum+=a[i+s.w];num++;}
        return num?(sum+num/2)/num:0;
    }
    void guides(){
        for(unsigned y=0;y<s.h;y++){
            unsigned x=s.cfa[(y&1)*2]==1?1:0;
            for(;x<s.w;x+=2){
                size_t i=size_t(y)*s.w+x;
                const int g=(y&&y+1<s.h&&x&&x+1<s.w)?
                    (int(a[i-1])+a[i+1]+a[i-s.w]+a[i+s.w]+2)/4:green(x,y);
                const unsigned ph=s.phase(x,y,0);
                guide[i]=gains.empty()?g:(g*gains[x/CELL*4+ph]+128)/256;
            }
        }
    }
    struct Neighbors {Features f;int anchor,activity;};
    Neighbors neighbors(unsigned x,unsigned y,unsigned ph)const{
        size_t i=size_t(y)*s.w+x,dy=size_t(s.w)*2;
        int l=x>=2?v[i-2]:(y>=2?v[i-dy]:0),u=y>=2?v[i-dy]:l;
        int ul=x>=2&&y>=2?v[i-dy-2]:u,ur=x+2<s.w&&y>=2?v[i-dy+2]:u;
        int l2=x>=4?v[i-4]:l,u2=y>=4?v[i-2*dy]:u,target=median_predict(l,u,ul);
        int n1,n2;
        if(split&&ph==anchorGreen){
            n1=y>=2&&x>=4?v[i-dy-4]-target:l-target;n2=y>=4&&x+2<s.w?v[i-2*dy+2]-target:u-target;
        }else if(s.cfa[ph]==1&&!split){n1=y&&x?a[i-s.w-1]:u;n2=y&&x+1<s.w?a[i-s.w+1]:u;n1-=target;n2-=target;}
        else {n1=x>=2?guide[i]-guide[i-2]:0;n2=y>=2?guide[i]-guide[i-dy]:0;}
        int activity=(std::abs(l-ul)+std::abs(u-ul)+(x>=2?errors[i-2]:0)+(y>=2?errors[i-dy]:0)+2)/4;
        return {{l-target,u-target,ul-target,ur-target,l2-target,u2-target,n1,n2,16},target,activity};
    }
    
};
// Common interior of the v1/v2 local regression decoder. Pre-sum the anchor
// coefficient and retain the previous two same-phase values in registers.
template<class E>
inline void local_pixels(Local&l,const std::vector<Coeff>&co,E&e){
    auto&s=l.s;auto &a=l.a;size_t dy=2ull*s.w;
    const int floor=l.gains.empty()?32:16+8*int(l.noise);
    for(unsigned pass=0;pass<(l.split?3u:2u);pass++){
        bool chroma=pass==(l.split?2u:1u);if(chroma)l.guides();else if(l.split&&pass==1)l.diagonal_guides();
        bool guides=chroma||(l.split&&pass==1);bool anchor=l.split&&!chroma&&pass==0;
        for(unsigned y=0;y<s.h;y++){
            if(l.split&&!chroma&&(y&1)!=pass)continue;
            const unsigned parity=((s.cfa[(y&1)*2]==1)==chroma),ph=s.phase(parity,y,0);
            int left=0,left2=0,errLeft=0;
            for(unsigned first=0;first<s.w;first+=CELL){
                const auto &c=co[(first/CELL)*4+ph];int center=256;
                for(int j=0;j<(guides?6:8);j++)center-=c[j];
                const unsigned xmax=std::min(first+CELL,s.w);
                for(unsigned x=first+parity;x<xmax;x+=2){
                    size_t i=size_t(y)*s.w+x;int p,activity;
                    if(x>=4&&x+2<s.w&&y>=4){
                        const int *up=l.v.data()+i-dy;
                        int u=up[0],ul=up[-2],median=median_predict(left,u,ul);
                        int n1,n2;if(guides){n1=l.guide[i]-l.guide[i-2];n2=l.guide[i]-l.guide[i-dy];}
                        else if(anchor){n1=up[-4];n2=up[2-ptrdiff_t(dy)];}
                        else {n1=a[i-s.w-1];n2=a[i-s.w+1];}
                        int64_t sum=128+16*c[8]+int64_t(center)*median+int64_t(c[0])*left+int64_t(c[1])*u+
                            int64_t(c[2])*ul+int64_t(c[3])*up[2]+int64_t(c[4])*left2+int64_t(c[5])*up[-ptrdiff_t(dy)]+
                            int64_t(c[6])*n1+int64_t(c[7])*n2;
                        p=std::clamp(int(sum>>8)+l.guide[i],0,65535);
                        activity=(std::abs(left-ul)+std::abs(u-ul)+errLeft+l.errors[i-dy]+2)/4;
                    }else{
                        auto nb=l.neighbors(x,y,ph);int64_t sum=128;
                        for(unsigned j=0;j<FEATURES;j++)sum+=int64_t(c[j])*nb.f[j];
                        p=std::clamp(nb.anchor+int(sum>>8)+l.guide[i],0,65535);activity=nb.activity;
                    }
                    int level=std::max(0,p-s.black);
                    unsigned ctx=ph*27+(level<floor?0:level<floor*8?9:18)+std::min<unsigned>(8u,static_cast<unsigned>(std::bit_width(unsigned(activity))));
                    a[i]=uint16_t(p+unfold(e.value(ctx)));
                    left2=left;left=int(a[i])-l.guide[i];l.v[i]=left;
                    errLeft=std::abs(int(a[i])-p);l.errors[i]=uint16_t(errLeft);
                }
            }
        }
    }
}
inline Words local_read(const Shape&s,View input,bool split=false,bool adaptive=false){
    need(s.bayer,"local green prediction requires Bayer");Words a(sample_count(s.w,s.h,s.ch));Local l(s,a,split);Cursor c{input};auto n=c.i();
    auto count=l.cells*4;auto data=expand(c.take(n),count*FEATURES*2+(adaptive?2+count*2:0));Cursor t{data};
    if(adaptive){l.noise=t.h();need(l.noise<=63,"invalid noise floor");l.gains.resize(count);for(auto &g:l.gains){g=t.h();need(g<=1024,"invalid green gain");}}std::vector<Coeff> co(l.cells*4);
    for(auto &v:co)for(auto &z:v)z=int16_t(t.h());
    RansReader r(c.v.subspan(c.pos));local_pixels(l,co,r);r.end();
    return a;
}
}

