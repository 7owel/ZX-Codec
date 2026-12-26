// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "kernels.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace w271::tight::detail {
struct Plane {
    int w{}, h{};
    std::vector<int16_t> v;
    Plane() = default;
    Plane(int width,int height) : w(width),h(height),v(size_t(w)*size_t(h)) {}
    int16_t* row(int y) { return v.data()+size_t(y)*w; }
    const int16_t* row(int y) const { return v.data()+size_t(y)*w; }
    int16_t& at(int x,int y) { return v[size_t(y)*w+x]; }
    int get(int x,int y) const {
        return v[size_t(std::clamp(y,0,h-1))*w+std::clamp(x,0,w-1)];
    }
};
struct Level {
    Plane low;
    std::array<Plane,3> bands;
    Level()=default;
    Level(int w,int h): low((w+1)/2,(h+1)/2),bands{Plane(w/2,(h+1)/2),Plane((w+1)/2,h/2),Plane(w/2,h/2)} {}
};
inline void vertical(Plane& lo,Plane& hi,LiftRow kernel,bool inverse) {
    if (!hi.h || !hi.w) return;
    auto predict=[&]{
        for (int y=0;y<hi.h;++y) kernel(hi.row(y),lo.row(y),lo.row(std::min(y+1,lo.h-1)),lo.w,false,!inverse);
    };
    auto update=[&]{
        for (int y=0;y<lo.h;++y) kernel(lo.row(y),hi.row(std::max(y-1,0)),hi.row(std::min(y,hi.h-1)),lo.w,true,inverse);
    };
    if (inverse) { update(); predict(); } else { predict(); update(); }
}
inline void horizontal(int16_t* lo, int16_t* hi,int lw,int hw,LiftRow kernel,bool inverse) {
    if (!hw) return;
    auto predict=[&]{
        const int inner = std::min(hw,lw-1);
        kernel(hi,lo,lo+1,inner,false,!inverse);
        if (inner != hw) {
            const int d=lo[hw-1];
            hi[hw-1]=int16_t(inverse ? hi[hw-1]+d : hi[hw-1]-d);
        }
    };
    auto update=[&]{
        const int first=(hi[0]+1)>>1;
        lo[0]=int16_t(inverse ? lo[0]-first : lo[0]+first);
        kernel(lo+1,hi,hi+1,hw-1,true,inverse);
        if (lw != hw) {
            const int last=(hi[hw-1]+1)>>1;
            lo[hw]=int16_t(inverse ? lo[hw]-last : lo[hw]+last);
        }
    };
    if (inverse) { update(); predict(); } else { predict(); update(); }
}
inline Level split(const Plane& p,LiftRow kernel) {
    Level level(p.w,p.h);
    for (int y=0;y<p.h;++y) {
        Plane &lo=(y&1)?level.bands[1]:level.low, &hi=(y&1)?level.bands[2]:level.bands[0];
        auto* l=lo.row(y/2); auto* r=hi.w?hi.row(y/2):nullptr;
        const auto* in=p.row(y);
        for(int x=0;x<lo.w;++x) l[x]=in[2*x];
        for(int x=0;x<hi.w;++x) r[x]=in[2*x+1];
        horizontal(l,r,lo.w,hi.w,kernel,false);
    }
    vertical(level.low,level.bands[1],kernel,false);
    vertical(level.bands[0],level.bands[2],kernel,false);
    return level;
}
inline Plane join(Level l,LiftRow kernel) {
    Plane p(l.low.w+l.bands[0].w,l.low.h+l.bands[1].h);
    vertical(l.low,l.bands[1],kernel,true);
    vertical(l.bands[0],l.bands[2],kernel,true);
    for (int y=0;y<p.h;++y) {
        Plane &lo=(y&1)?l.bands[1]:l.low, &hi=(y&1)?l.bands[2]:l.bands[0];
        auto* a=lo.row(y/2); auto* b=hi.w?hi.row(y/2):nullptr;
        horizontal(a,b,lo.w,hi.w,kernel,true);
        for (int x=0;x<lo.w;++x) p.at(2*x,y)=a[x];
        for (int x=0;x<hi.w;++x) p.at(2*x+1,y)=b[x];
    }
    return p;
}

using Term=std::array<int,4>;
using Weights=std::array<int16_t,16>;
struct Prediction {
    int base, regime;
    Term f;
    int value(const Weights& weights) const {
        int delta=128;
        for(int k=0;k<4;++k) delta+=f[k]*weights[4*regime+k];
        return std::clamp(base+(delta>>8),0,255);
    }
};
inline Prediction vertical_prediction(const Plane& p,int x,int y) {
    const int last_even=(p.h-1)&~1;
    const int t=y-1,b=std::min(y+1,last_even);
    const int n=p.get(x,t),s=p.get(x,b),nw=p.get(x-1,t),ne=p.get(x+1,t),sw=p.get(x-1,b),se=p.get(x+1,b);
    const int axial=std::abs(n-s),forward=std::abs(nw-se),back=std::abs(ne-sw);
    const int mid=(n+s)>>1;
    return {mid,1+(forward<axial && forward<=back ? 1 : back<axial ? 2 : 0),
            {((nw+se+1)>>1)-mid,((ne+sw+1)>>1)-mid,
             (n+s-p.get(x,t-2)-p.get(x,std::min(b+2,last_even))+2)>>2,
             (nw+ne-2*n-sw-se+2*s+2)>>2}};
}
inline int cross(int a,int b,int c,int d) {
    const int f=std::abs(a-b)+1,s=std::abs(c-d)+1;
    return ((a+b)*s+(c+d)*f+f+s)/(2*(f+s));
}
inline Prediction diagonal_prediction(const Plane& p,int x,int y) {
    const int xe=(p.w-1)&~1,ye=(p.h-1)&~1;
    const int l=x-1,r=std::min(x+1,xe),t=y-1,b=std::min(y+1,ye);
    const int a=p.get(l,y),d=p.get(r,y),c=p.get(x,t),e=p.get(x,b);
    const int nw=p.get(l,t),ne=p.get(r,t),sw=p.get(l,b),se=p.get(r,b);
    const int ax=a+d+c+e,di=nw+ne+sw+se,base=cross(a,d,c,e);
    return {base,0,{((ax+2)>>2)-base,(ax-di+2)>>2,cross(nw,se,ne,sw)-((di+2)>>2),
                    (ax-p.get(l-2,y)-p.get(std::min(r+2,xe),y)-p.get(x,t-2)-p.get(x,std::min(b+2,ye))+2)>>2}};
}
inline void luma_inverse(Plane& p,Level& l,const Weights& weights) {
    auto transfer=[&](int x,int y,Plane& band,int predictor) {
        int value=band.at(x/2,y/2)+predictor;
        if(unsigned(value)>255) throw std::runtime_error("luma outside RGB8");
        p.at(x,y)=int16_t(value);
    };
    auto anchors=[&]{
        auto& h=l.bands[0]; auto& v=l.bands[1];
        for(int y=0;y<l.low.h;++y) for(int x=0;x<l.low.w;++x) {
            int sum=(h.w?h.get(x-1,y)+h.get(x,y):0)+(v.h?v.get(x,y-1)+v.get(x,y):0);
            transfer(2*x,2*y,l.low,-((sum+4)>>3));
        }
    };
    anchors();
    for(int y=0;y<p.h;y+=2) for(int x=1;x<p.w;x+=2)
        transfer(x,y,l.bands[0],(p.get(x-1,y)+p.get(std::min(x+1,(p.w-1)&~1),y))>>1);
    for(int y=1;y<p.h;y+=2) for(int x=0;x<p.w;x+=2)
        transfer(x,y,l.bands[1],vertical_prediction(p,x,y).value(weights));
    for(int y=1;y<p.h;y+=2) for(int x=1;x<p.w;x+=2)
        transfer(x,y,l.bands[2],diagonal_prediction(p,x,y).value(weights));
}
}
