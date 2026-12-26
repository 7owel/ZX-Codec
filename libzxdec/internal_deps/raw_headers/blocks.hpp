// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "entropy.hpp"
namespace rw {
// A scale tag covers 32 consecutive folded prediction errors. The decoder knows its
// distribution before reconstructing CFA values and can advance four separate ANS states.
constexpr unsigned PART=32,MODELS=32;



inline Words block_read(View data,size_t n){
    Cursor c{data};unsigned part=c.b();need(part==16||part==32||part==64,"invalid entropy block size");size_t count=(n+part-1)/part;auto nb=c.i();
    auto table=expand(c.take(nb),MODELS*ALPHABET*2+count);Cursor m{table};
    struct Entry{uint16_t f,start,base,bits;};
    auto bank=std::make_unique_for_overwrite<Entry[]>(MODELS*TOTAL);std::array<bool,MODELS> used{};
    for(unsigned k=0;k<MODELS;k++){unsigned at=0;
        for(unsigned s=0;s<ALPHABET;s++){
            auto f=m.h();need(at+f<=TOTAL,"invalid block distribution");if(!f)continue;
            std::fill_n(bank.get()+k*TOTAL+at,f,Entry{f,uint16_t(at),uint16_t(Token::base(s)),uint16_t(Token::length(s))});at+=f;
        }need(at==0||at==TOTAL,"short block distribution");used[k]=at!=0;
    }
    auto cls=m.take(count);auto nx=c.i();BitReader extra{c.take(nx)};uint32_t states[4];
    for(auto &x:states){x=c.i();need(x>=RANS_L,"invalid block state");}
    auto src=c.v.data()+c.pos,end=c.v.data()+c.v.size();Words out(n);
    for(size_t b=0;b<count;b++){
        unsigned k=cls[b];need(k<MODELS&&used[k],"invalid block class");auto lut=bank.get()+k*TOTAL;
        size_t stop=std::min(n,(b+1)*part);
        for(size_t i=b*part;i<stop;i++){auto &x=states[i&3];unsigned at=x&(TOTAL-1);auto e=lut[at];
            x=e.f*(x>>SCALE)+at-e.start;
            while(x<RANS_L){need(src<end,"truncated block state");x=(x<<8)|*src++;}
            out[i]=uint16_t(e.base+(e.bits?extra.get(e.bits):0));
        }
    }
    need(src==end,"trailing block data");extra.end();for(auto x:states)need(x==RANS_L,"block state endpoint");return out;
}
}
