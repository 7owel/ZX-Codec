// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "tile_crc32.hpp"
#include "../common/image_metadata.hpp"
#if defined(ZX_TILE_RUNTIME_DISPATCH)
#include "v22_pclmul.hpp"
#include "zx_simd_runtime.h"
#endif
#include <array>
#include <string_view>

namespace zx::tile_integrity {
constexpr u32 flag=4;
struct Crc32 {
    u32 state=UINT32_MAX;
    void add(const void* data,size_t size){
        const auto* bytes=static_cast<const Byte*>(data);
#if defined(ZX_TILE_RUNTIME_DISPATCH)
        if(size>=64 && zx_simd_pclmul()){
            state=zx_v22_avx2::crc32_pclmul(state,bytes,size);
            return;
        }
#endif
        state=zx_tile_crc32::slice8(state,bytes,size);
    }
    u32 value() const {return ~state;}
};
inline u32 packet_crc(u64 index,u32 mode,View raw){
    Byte prefix[16];
    for(unsigned i=0;i<8;++i)prefix[i]=Byte(index>>(8*i));
    zx_v22::store32(prefix+8,mode);
    zx_v22::store32(prefix+12,u32(raw.size()));
    Crc32 crc;
    crc.add(prefix,sizeof prefix);
    crc.add(raw.data(),raw.size());
    return crc.value();
}
template<class Header,class Records>
u32 metadata_crc(const Header& header,const Records& layers,std::string_view names,View icc,View display={}){
    Crc32 crc;
    crc.add(&header,sizeof header);
    crc.add(layers.data(),layers.size()*sizeof(typename Records::value_type));
    crc.add(names.data(),names.size());
    crc.add(icc.data(),icc.size());
    crc.add(display.data(),display.size());
    return crc.value();
}
template<class Reader,class Header,class Records>
u64 read_metadata(Reader& reader,const Header& header,Records& layers,std::string& names,Bytes& icc,zx_image_metadata& metadata){
    const size_t layer_bytes=layers.size()*sizeof(typename Records::value_type);
    zx_display_metadata::Wire extension{};
    const size_t extra=(header.flags&zx_display_metadata::tile_flag)?extension.size():0;
    const size_t bytes=layer_bytes+names.size()+icc.size()+extra+(reader.has_checksum?4:0);
    std::array<Byte,4096> inline_metadata;
    Bytes tail;
    if(bytes<=inline_metadata.size())reader.read(sizeof header,inline_metadata.data(),bytes);
    u64 at=sizeof header;
    auto take=[&](void* dst,size_t n,bool last){
        if(!n)return;
        if(bytes<=inline_metadata.size()){
            std::memcpy(dst,inline_metadata.data()+at-sizeof header,n);
        }else if(last && reader.has_checksum){
            // Read the integrity word as part of the last metadata range.
            tail.resize(n+4);
            reader.read(at,tail.data(),tail.size());
            std::memcpy(dst,tail.data(),n);
        }else{
            reader.read(at,dst,n);
        }
        at+=n;
    };
    take(layers.data(),layer_bytes,names.empty() && icc.empty() && !extra);
    take(names.data(),names.size(),icc.empty() && !extra);
    take(icc.data(),icc.size(),!extra);
    take(extension.data(),extra,true);
    if(reader.has_checksum){
        const auto crc=bytes<=inline_metadata.size()?View(inline_metadata).subspan(size_t(at-sizeof header),4):View(tail).last(4);
        need(zx_v22::read32(crc)==metadata_crc(header,layers,names,icc,View(extension).first(extra)),"ZXIL metadata checksum mismatch");
        at+=4;
    }
    if(extra)need(zx_display_metadata::decode(extension,metadata),"Invalid ZXIL display metadata");
    return at;
}
inline View verify_packet(u64 index,u32 mode,View packed){
    need(packed.size()>=4,"Missing ZXIL tile checksum");
    const auto raw=packed.first(packed.size()-4);
    need(zx_v22::read32(packed.last(4))==packet_crc(index,mode,raw),"ZXIL tile checksum mismatch");
    return raw;
}

// Checksummed writers lay out the packets consecutively in index order.
// The neighboring entries bind offset and size without another positioned read.
template<class Reader,class Entry,class Read>
size_t read_entries(Reader& reader,u64 index,Entry* entries,size_t count,const Read& read_at){
    const u64 total=(reader.data-reader.dir)/sizeof(Entry);
    need(index<=total && count<=total-index,"Invalid ZXIL tile index");
    const auto read=[&](u64 begin,Entry* dst,size_t n){
        read_at(reader.dir+begin*sizeof(Entry),dst,n*sizeof(Entry));
    };
    if(!reader.has_checksum){read(index,entries,count);return count*sizeof(Entry);}
    const size_t before=index!=0,after=index+count<total;
    std::array<Entry,3> neighbors;
    std::vector<Entry> large;
    const auto span=count+before+after;
    if(span>neighbors.size())large.resize(span);
    auto* bounded=span<=neighbors.size()?neighbors.data():large.data();
    read(index-before,bounded,span);
    const u64 start=before?bounded[0].offset:reader.data;
    const u32 size=before?bounded[0].size:0;
    need(start>=reader.data && start<=reader.d.file_bytes && size<=reader.d.file_bytes-start,
         "Invalid checksummed ZXIL directory offset");
    u64 next=start+size;
    for(size_t i=0;i<count;++i){
        const Entry& entry=bounded[before+i];
        need(entry.offset==next && entry.size>=4 && entry.size<=reader.d.file_bytes-next,
             "Invalid checksummed ZXIL tile extent");
        next+=entry.size;
        entries[i]=entry;
    }
    need(next==(after?bounded[before+count].offset:reader.d.file_bytes),
         "Noncontiguous checksummed ZXIL directory");
    return span*sizeof(Entry);
}
template<class Reader,class Entry>
size_t read_entries(Reader& reader,u64 index,Entry* entries,size_t count){
    return read_entries(reader,index,entries,count,[&](u64 offset,void* dst,size_t size){
        reader.read(offset,dst,size);
    });
}
}
