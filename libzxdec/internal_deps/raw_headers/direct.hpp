// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "predict.hpp"
#include <cmath>
namespace rw {
// Adapted from W179 four-phase absolute-symbol rANS. Tables are local to an independent strip.

struct AbsTable {std::array<uint16_t,1024> f{},start{};};

inline Words direct_read(const Shape&s,View b){
    need(s.bayer,"absolute phase mode requires CFA");Cursor in{b};auto n=in.i();auto tab=expand(in.take(n),4*1024*2);Cursor c{tab};
    struct Entry{uint16_t v,start,freq;};std::vector<Entry> lut(4*TOTAL);
    for(unsigned p=0;p<4;p++){unsigned at=0;for(unsigned v=0;v<1024;v++){auto f=c.h();need(at+f<=TOTAL,"invalid absolute table");
        std::fill_n(lut.begin()+p*TOTAL+at,f,Entry{uint16_t(v),uint16_t(at),f});at+=f;}need(at==TOTAL,"incomplete absolute table");}
    uint32_t states[4];for(auto &x:states){x=in.i();need(x>=RANS_L,"invalid absolute stream");}
    Words a(sample_count(s.w,s.h,s.ch));size_t i=0;
    for(unsigned y=0;y<s.h;y++)for(unsigned x=0;x<s.w;x++,i++){
        auto &k=states[i&3];unsigned r=k&(TOTAL-1);auto e=lut[s.phase(x,y,0)*TOTAL+r];a[i]=e.v;k=e.freq*(k>>SCALE)+r-e.start;
        while(k<RANS_L)k=(k<<8)|in.b();
    }
    in.end();for(auto x:states)need(x==RANS_L,"absolute stream terminal mismatch");return a;
}
}

