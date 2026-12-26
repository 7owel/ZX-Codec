// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../common/codec_error.hpp"
#include "zstd.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace zx_v22 {
using Byte = uint8_t;
using View = std::span<const Byte>;
using Bytes = std::vector<Byte>;
struct Page { int32_t x,y; uint32_t w,h,ch,type; uint64_t first; };
struct Reference { uint32_t index,x,y; };
inline bool dependent(uint32_t mode) { return mode>=40 && mode<=50; }
inline bool new_mode(uint32_t mode) { return (mode>=32 && mode<=36) || dependent(mode); }
inline bool eligible(uint32_t type,uint32_t mask) {
    return (type==1 && (mask&1)) || (type==2 && (mask&2));
}
inline uint32_t read32(View bytes) {
    if(bytes.size()<4) zx_codec_error::fail("Missing ZXIL reference index");
    return uint32_t(bytes[0]) | uint32_t(bytes[1])<<8 | uint32_t(bytes[2])<<16 | uint32_t(bytes[3])<<24;
}
inline void store32(Byte* out,uint32_t v) {
    for(unsigned i=0;i<4;++i)out[i]=Byte(v>>(8*i));
}
inline bool reference_site(const Page& base,const Page& target,uint32_t tile,
                           uint32_t x,uint32_t y,uint32_t w,uint32_t h,Reference& out) {
    if(!tile || !w || !h || x>=target.w || y>=target.h || x%tile || y%tile ||
       w!=std::min(tile,target.w-x) || h!=std::min(tile,target.h-y) ||
       base.type!=target.type || !eligible(target.type,3) || target.ch<3 || base.ch<target.ch) return false;
    const int64_t bx=int64_t(target.x)+x-base.x, by=int64_t(target.y)+y-base.y;
    if(bx<0 || by<0 || bx>=base.w || by>=base.h || bx%tile || by%tile ||
       w!=std::min(tile,base.w-uint32_t(bx)) || h!=std::min(tile,base.h-uint32_t(by))) return false;
    const uint64_t pos=(by/tile)*uint64_t(1+(base.w-1)/tile)+bx/tile;
    if(base.first>UINT32_MAX || pos>UINT32_MAX-base.first) return false;
    out={uint32_t(base.first+pos),uint32_t(bx),uint32_t(by)};
    return true;
}
inline size_t pixel_bytes(uint32_t w,uint32_t h,uint32_t ch,uint32_t type) {
    if(!w || !h || w>1024 || h>1024 || (ch!=3 && ch!=4) || !eligible(type,3))
        zx_codec_error::fail("Invalid ZXIL prediction layout");
    return size_t(w)*h*ch*type; // integer sample ids 1 and 2 also give their byte widths
}
inline void check_reference(View ref,uint32_t w,uint32_t h,uint32_t ch,uint32_t type,uint32_t rc) {
    if(rc<ch || ref.size()!=pixel_bytes(w,h,rc,type))
        zx_codec_error::fail("Invalid ZXIL reference pixel layout");
}
template<class T> inline T load(const Byte* p) {
    if constexpr(sizeof(T)==1) return *p;
    else return T(uint32_t(p[0]) | uint32_t(p[1])<<8);
}
template<class T> inline void store(Byte* p,T v) {
    p[0]=Byte(v);
    if constexpr(sizeof(T)==2) p[1]=Byte(v>>8);
}
template<class T> inline T predict(uint32_t mode,T left,T up,T corner) {
    const int gradient=int(left)+int(up)-int(corner);
    switch(mode) {
        case 32: case 35: return left;
        case 33: return T(std::clamp(gradient,int(std::min(left,up)),int(std::max(left,up))));
        case 34: return T(gradient);
        default: return 0; // 36, unpredicted planes; mode 35 has separate byte lanes
    }
}
template<class T> inline T inverse(uint32_t mode,T value,T left,T up,T corner) {
    if constexpr(sizeof(T)==2) {
        if(mode==35) return T((uint32_t(Byte((value>>8)+(left>>8)))<<8) | Byte(value+left));
    }
    return T(value+predict(mode,left,up,corner));
}
struct Decoder {
    std::unique_ptr<ZSTD_DCtx,decltype(&ZSTD_freeDCtx)> context{nullptr,ZSTD_freeDCtx};
    Bytes coded;
};
template<class Window> inline size_t channel_plane(const Window& win){
    if constexpr(requires {win.plane_stride;})return win.plane_stride;
    else return 0;
}
// Reconstruct each shared residual row once, then scatter its requested spans.
template<class T,class Window> inline void reconstruct(uint32_t mode,View planes,uint32_t w,uint32_t h,uint32_t ch,
        View ref,uint32_t rc,size_t ref_stride,uint32_t origin_x,uint32_t origin_y,std::span<const Window> windows) {
    const size_t count=size_t(w)*h;
    uint32_t x0=w,x1=0,y0=h,y1=0;
    for(const auto& win:windows){
        x0=std::min(x0,win.x0);x1=std::max(x1,win.x1);
        y0=std::min(y0,win.y0);y1=std::max(y1,win.y1);
    }
    const uint32_t first_row=(mode==33 || mode==34)?0:y0;
    const uint32_t first_col=mode==36?x0:0;
    for(uint32_t c=0;c<ch;++c){
        std::array<T,1024> previous{};
        const Byte* plane=planes.data()+size_t(c)*count*sizeof(T);
        for(uint32_t y=first_row;y<y1;++y){
            const Byte* row=plane+size_t(y)*w;
            T left=0,corner=0;
            for(uint32_t x=first_col;x<x1;++x){
                T v=row[x];
                if constexpr(sizeof(T)==2)v=T(v|uint32_t(row[x+count])<<8);
                const T up=previous[x];
                left=inverse<T>(mode,v,left,up,corner);
                corner=up;
                previous[x]=left;
            }
            for(const auto& win:windows){
                if(y<win.y0 || y>=win.y1)continue;
                const size_t ps=channel_plane(win),step=ps?sizeof(T):ch*sizeof(T);
                Byte* dst=win.dst+size_t(y-win.y0)*win.stride+c*(ps?ps:sizeof(T));
                const Byte* base=ref.empty()?nullptr:ref.data()+size_t(y-origin_y)*ref_stride+
                                      ((win.x0-origin_x)*rc+c)*sizeof(T);
                for(uint32_t x=win.x0;x<win.x1;++x){
                    T v=previous[x];
                    if(base){v=T(v+load<T>(base));if(x+1<win.x1)base+=rc*sizeof(T);}
                    store(dst+(x-win.x0)*step,v);
                }
            }
        }
    }
}
inline void expand_prediction(View payload,uint32_t w,uint32_t h,uint32_t ch,uint32_t type,Decoder& decoder){
    const size_t n=pixel_bytes(w,h,ch,type);
    if(payload.empty() || payload.size()>n || ZSTD_getFrameContentSize(payload.data(),payload.size())!=n ||
       ZSTD_findFrameCompressedSize(payload.data(),payload.size())!=payload.size())
        zx_codec_error::fail("Invalid ZXIL prediction frame");
    if(!decoder.context) decoder.context.reset(ZSTD_createDCtx());
    auto& coded=decoder.coded;
    coded.resize(n);
    if(!decoder.context || ZSTD_decompressDCtx(decoder.context.get(),coded.data(),n,payload.data(),payload.size())!=n)
        zx_codec_error::fail("Cannot decode ZXIL prediction");
}
template<class Window> inline void emit_predictions(uint32_t mode,View coded,uint32_t w,uint32_t h,uint32_t ch,
                                                 uint32_t type,View ref,uint32_t rc,size_t stride,uint32_t origin_x,
                                                 uint32_t origin_y,std::span<const Window> windows){
    if(mode==45){
        for(const auto& win:windows){
            const size_t step=ch*type,ref_step=rc*type,plane=channel_plane(win);
            for(uint32_t y=0;y<win.y1-win.y0;++y){
                const auto* src=ref.data()+size_t(y+win.y0-origin_y)*stride+(win.x0-origin_x)*ref_step;
                auto* dst=win.dst+size_t(y)*win.stride;
                const uint32_t width=win.x1-win.x0;
                if(!plane && ch==rc)std::memcpy(dst,src,width*step);
                else for(uint32_t x=0;x<width;++x){
                    if(!plane)std::memcpy(dst+x*step,src+x*ref_step,step);
                    else for(uint32_t c=0;c<ch;++c)std::memcpy(dst+c*plane+x*type,src+x*ref_step+c*type,type);
                }
            }
        }
        return;
    }
    if(dependent(mode))mode-=8;
    if(type==1)reconstruct<Byte>(mode,coded,w,h,ch,ref,rc,stride,origin_x,origin_y,windows);
    else reconstruct<uint16_t>(mode,coded,w,h,ch,ref,rc,stride,origin_x,origin_y,windows);
}
template<class Window> inline void decode_window(uint32_t mode,View payload,uint32_t w,uint32_t h,uint32_t ch,uint32_t type,
                                                  View reference,uint32_t ref_channels,const Window& win,Decoder& decoder){
    pixel_bytes(w,h,ch,type);
    if(!new_mode(mode) || win.x0>=win.x1 || win.x1>w || win.y0>=win.y1 || win.y1>h)
        zx_codec_error::fail("Invalid ZXIL prediction mode or window");
    if(dependent(mode)){
        check_reference(reference,win.x1-win.x0,win.y1-win.y0,ch,type,ref_channels);
        if(payload.size()<4 || (mode==45 && payload.size()!=4))zx_codec_error::fail("Invalid reference payload");
        payload=payload.subspan(4);
    }else if(!reference.empty())zx_codec_error::fail("Unexpected ZXIL reference pixels");
    if(mode!=45)expand_prediction(payload,w,h,ch,type,decoder);
    emit_predictions(mode,decoder.coded,w,h,ch,type,reference,ref_channels,
                    size_t(win.x1-win.x0)*ref_channels*type,win.x0,win.y0,std::span(&win,1));
}
inline void decode(uint32_t mode,View payload,uint32_t w,uint32_t h,uint32_t ch,uint32_t type,
                   View reference,uint32_t ref_channels,std::span<Byte> output) {
    if(output.size()!=pixel_bytes(w,h,ch,type)) zx_codec_error::fail("Invalid ZXIL prediction output");
    struct FullTile { uint32_t x0,y0,x1,y1; Byte* dst; size_t stride; };
    const FullTile win{0,0,w,h,output.data(),size_t(w)*ch*type};
    Decoder decoder;
    decode_window(mode,payload,w,h,ch,type,reference,ref_channels,win,decoder);
}
}
