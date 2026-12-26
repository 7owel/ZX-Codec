// SPDX-License-Identifier: Apache-2.0
#include "zxi8.hpp"
#include "w102_band.hpp"
#include "tight/tight.hpp"
#include "highdepth/highdepth.hpp"
#include "zstd.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace zx8 {
namespace {
using View=std::span<const Byte>;
void need(bool ok,const char* why) { if (!ok) throw std::runtime_error(why); }
size_t packed_size(size_t area,unsigned channels) { return 24*((area+7)/8)+(channels==4?area:0); }
void scalar_unpack(View bits,std::span<Byte> dst,unsigned w,unsigned ch) {
    const size_t area=dst.size()/ch, pitch=(area+7)/8;
    for (size_t i=0;i<area;++i) {
        int deltas[3]{};
        for (unsigned c=0;c<3;++c) {
            unsigned z=0;
            for (unsigned b=0;b<8;++b) z|=((bits[(8*c+b)*pitch+i/8]>>(i%8))&1)<<b;
            deltas[c]=int(z>>1)^-int(z&1);
        }
        const int rgb[]={deltas[0]+deltas[1],deltas[0],deltas[0]+deltas[2]};
        for (unsigned c=0;c<ch;++c) {
            const int d=c==3?bits[24*pitch+i]:rgb[c];
            dst[ch*i+c]=Byte(d+(i>=w?dst[ch*(i-w)+c]:0));
        }
    }
}
void inflate(View frame,std::span<Byte> output) {
    need(!frame.empty() && ZSTD_getFrameContentSize(frame.data(),frame.size())==output.size() &&
        ZSTD_findFrameCompressedSize(frame.data(),frame.size())==frame.size() &&
        ZSTD_decompress(output.data(),output.size(),frame.data(),frame.size())==output.size(),
        "Invalid ZXI8 Zstandard frame.");
}
}
void decode_stripe(View s,std::span<Byte> dst,unsigned w,unsigned h,unsigned ch,Byte mode) {
    need(!s.empty(),"Empty ZXI8 stripe.");
    if (mode==1 || (mode==3 && s[0]=='T')) {
        need(ch==3,"Invalid tight RGB stripe.");
        w271::tight::decode8_into(s,w,h,1,w271::tight::Simd::automatic,dst);
        return;
    }
    if (mode==0 || (mode==3 && s[0]==4)) {
        if (mode==3) s=s.subspan(1);
        auto samples=w271::highdepth::decode(s,w,h,Byte(ch),8);
        std::transform(samples.begin(),samples.end(),dst.begin(),[](uint16_t sample){return Byte(sample);});
        return;
    }
    const auto kind=s[0]; s=s.subspan(1);
    if (kind==5) {
        need(ch==3,"Invalid RGB tile band.");
        zxw102::decode_band(s,w,h,dst);
        return;
    }
    if (kind==0) {
        need(s.size()==dst.size(),"Invalid literal ZXI8 stripe."); std::memcpy(dst.data(),s.data(),s.size());
    } else if (kind==1) inflate(s,dst);
    else if (kind==2) {
        Bytes bits(packed_size(size_t(w)*h,ch));
        inflate(s,bits);
        if (has_avx2()) unpack_avx2(bits.data(),dst.data(),w,h,ch);
        else scalar_unpack(bits,dst,w,ch);
    } else throw std::runtime_error("Unknown ZXI8 stripe method.");
}
bool has_avx2() {
#ifdef ZXI_X86
    const bool supported=::zx_host::constant([]{return w271::tight::resolve_simd(w271::tight::Simd::automatic)!=w271::tight::Simd::scalar;});
    return supported;
#else
    return false;
#endif
}
}
