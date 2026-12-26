// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "common.hpp"
#include "tile/v22_decode.hpp"
#include "tile/tile_integrity.hpp"
#include "common/image_metadata.hpp"

namespace zx {
#pragma pack(push,1)
struct Header {
    char magic[4]; uint16_t major,minor;
    u32 head,flags,w,h,layers,preview,tile,names,icc,reserved;
    u64 tiles,file_bytes;
};
struct LayerDisk {
    int32_t x,y;u32 w,h,ch,type,opacity,blend,visible,levels,name_offset,name_size;
    u64 tile_base,reserved;
};
struct Entry {u64 offset;u32 size,mode;};
#pragma pack(pop)
static_assert(sizeof(Header)==64 && sizeof(LayerDisk)==64 && sizeof(Entry)==16);

struct Level {u32 w,h,nx,ny;u64 base;};
struct Index {
    zxil_layer a{}; std::string name;
    std::vector<Level> levels;
};
using Indices=std::vector<Index>;

inline u64 add_levels(Index& item,u64 base,u32 t,u32 count_levels){
    u32 w=item.a.width,h=item.a.height;
    need(count_levels>=1 && count_levels<=levels(w,h),"Invalid mip count");
    for(u32 level=0;level<count_levels;++level){
        auto nx=grid(w,t),ny=grid(h,t);
        auto count=u64(nx)*ny;
        need(count<=(UINT64_MAX/sizeof(Entry))-base,"Tile directory is too large");
        item.levels.push_back({w,h,nx,ny,base});base+=count;
        w=half(w);h=half(h);
    }
    return base;
}

inline u64 index_start(const Header& h){
    return sizeof(Header)+u64(h.layers+h.preview)*sizeof(LayerDisk)+h.names+h.icc+
           ((h.flags&zx_display_metadata::tile_flag)?zx_display_metadata::wire_size:0)+
           ((h.flags&tile_integrity::flag)?4:0);
}
}
