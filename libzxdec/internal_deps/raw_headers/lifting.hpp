// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "predict.hpp"
namespace rw {
// Separate the four CFA phases. On each phase a checkerboard refinement uses only
// coarser samples. The second green and both chroma planes use decoded green guides.
struct Lift {
    Shape s;Words&a;unsigned ph,w,h;int gain;unsigned noise;
    std::vector<int> v,base;
    int green(unsigned x,unsigned y)const{
        unsigned sx=2*x+(ph&1),sy=2*y+(ph>>1);
        int sum=0,num=0;bool secondGreen=s.cfa[ph]==1;
        for(int j=0;j<4;j++){
            int dx=secondGreen?((j&1)?1:-1):std::array<int,4>{-1,1,0,0}[j];
            int dy=secondGreen?((j&2)?1:-1):std::array<int,4>{0,0,-1,1}[j];
            int xx=int(sx)+dx,yy=int(sy)+dy;
            if(xx>=0&&yy>=0&&xx<int(s.w)&&yy<int(s.h)){sum+=a[size_t(yy)*s.w+xx];num++;}
        }
        return num?(sum+num/2)/num:0;
    }
    Lift(Shape shape,Words& data,unsigned phase,bool guided,int slope,unsigned floor):
        s(shape),a(data),ph(phase),w((s.w+1-(ph&1))/2),h((s.h+1-(ph>>1))/2),
        gain(slope),noise(floor),v(size_t(w)*h),base(v.size()){
        if(guided)for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)base[size_t(y)*w+x]=green(x,y);
        
        for(auto&g:base)g=(g*gain+128)/256;
    }
    size_t index(unsigned x,unsigned y)const{return size_t(2*y+(ph>>1))*s.w+2*x+(ph&1);}
    template<class C> void run(C&coder){
        auto emit=[&](int x,int y,int p,int activity){
            size_t i=size_t(y)*w+x,at=index(x,y);int pred=std::clamp(p+base[i],0,65535);
            unsigned level=unsigned(std::max(0,pred-s.black)),t=16+noise*8;
            unsigned ctx=ph*27+(level<t?0:level<8*t?9:18)+std::min(8u,unsigned(std::bit_width(unsigned(activity))));
            a[at]=uint16_t(pred+unfold(coder.value(ctx)));
            v[i]=int(a[at])-base[i];
        };
        auto sample=[&](int x,int y,int dx,int dy,int back){
            x+=dx;y+=dy;return x>=0&&y>=0&&x<int(w)&&y<int(h)?v[size_t(y)*w+x]:back;
        };
        constexpr int missing=INT_MIN;
        for(unsigned y=0;y<h;y+=8)for(unsigned x=0;x<w;x+=8){
            int u=sample(x,y,0,-8,0),l=sample(x,y,-8,0,u);if(!y)u=l;
            int ul=sample(x,y,-8,-8,u);emit(x,y,median_predict(l,u,ul),(std::abs(l-ul)+std::abs(u-ul))/2);
        }
        for(int d=4;d;d/=2)for(int pass=0;pass<2;pass++){
            for(int y=pass?0:d;y<int(h);y+=pass?d:2*d){
                int first=pass?((y/d)&1?0:d):d;
                for(int x=first;x<int(w);x+=2*d){
                    int a0,a1,b0,b1;
                    if(!pass){a0=sample(x,y,-d,-d,missing);a1=sample(x,y,d,d,missing);
                              b0=sample(x,y,d,-d,missing);b1=sample(x,y,-d,d,missing);}
                    else{a0=sample(x,y,-d,0,missing);a1=sample(x,y,d,0,missing);
                         b0=sample(x,y,0,-d,missing);b1=sample(x,y,0,d,missing);}
                    int sum=0,count=0;for(int j:{a0,a1,b0,b1})if(j!=missing){sum+=j;count++;}
                    if(!count){emit(x,y,0,0);continue;}
                    int p=sum/count,activity=0;
                    if(count==4){
                        int da=std::abs(a0-a1),db=std::abs(b0-b1);activity=(da+db)/4;
                        int floor=1+int(noise);
                        if(da*2+floor<db)p=(3*(a0+a1)+b0+b1+4)/8;
                        if(db*2+floor<da)p=(3*(b0+b1)+a0+a1+4)/8;
                    }else{for(int j:{a0,a1,b0,b1})if(j!=missing)activity+=std::abs(j-p);activity/=count;}
                    emit(x,y,p,activity);
                }
            }
        }
    }
};
inline std::array<unsigned,4> order(const Shape&s){
    std::array<unsigned,4> phases{};int i=0;for(unsigned color:{1u,0u,2u})for(unsigned p=0;p<4;p++)if(s.cfa[p]==color)phases[i++]=p;
    return phases;
}

inline Words lift_read(const Shape&s,View data){
    need(s.bayer,"lifting requires CFA");Words a(sample_count(s.w,s.h,s.ch));Cursor c{data};int gains[4],noise[4];
    for(unsigned i=0;i<4;i++){gains[i]=c.h();noise[i]=c.b();need(gains[i]<=1024&&noise[i]<=63,"invalid lifting parameters");}
    RansReader e(data.subspan(c.pos));auto phases=order(s);
    for(unsigned i=0;i<4;i++){Lift l(s,a,phases[i],i!=0,gains[i],noise[i]);l.run(e);}e.end();return a;
}
}
