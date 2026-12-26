// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../common/codec_error.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace zx_edit {
using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;
enum class Kind : uint8_t { raster, start, end };
struct Node {
    Kind kind = Kind::raster;
    bool visible = true, locked = false;
    uint8_t opacity = 255;
    uint32_t blend = 0x6e6f726d, page = UINT32_MAX;
    std::string name;
};
struct Parts { View names, tree; };
inline void need(bool yes) {
    if (!yes) zx_codec_error::fail("Invalid ZXIL editable layer tree");
}
inline uint32_t word(View bytes) {
    need(bytes.size() >= 4);
    return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
}
inline Parts split(View names) {
    need(names.size() >= 4);
    const size_t n = word(names.last(4));
    need(n >= 8 && n <= names.size()-4);
    const size_t start = names.size()-4-n;
    return {names.first(start), names.subspan(start,n)};
}
inline bool valid_name(std::string_view s) {
    for (size_t i=0;i<s.size();) {
        const uint8_t lead=s[i++];
        if (!lead) return false;
        if (lead<128) continue;
        if (lead<0xc2 || lead>0xf4) return false;
        const unsigned n=lead<0xe0?1:lead<0xf0?2:3;
        uint32_t code=lead & (0x7f >> (n+1));
        if (s.size()-i<n) return false;
        for (unsigned j=0;j<n;++j) {
            const uint8_t b=s[i++];
            if ((b&0xc0)!=0x80) return false;
            code=(code<<6)|(b&0x3f);
        }
        if ((n==2 && code<0x800) || (n==3 && code<0x10000) ||
            (code>=0xd800 && code<=0xdfff) || code>0x10ffff) return false;
    }
    return true;
}
inline void check_nodes(std::span<const Node> nodes, uint32_t pages) {
    need(pages && pages <= nodes.size() && nodes.size() <= 65535);
    uint32_t raster = 0, depth = 0;
    Kind first_marker = Kind::raster;
    for (const auto& n : nodes) {
        need(n.name.size() <= 65535 && valid_name(n.name));
        need(n.blend != 0);
        if (n.kind == Kind::raster) {
            need(n.page == raster++ && n.blend != 0x70617373);
        } else {
            need((n.kind == Kind::start || n.kind == Kind::end) && n.page == UINT32_MAX);
            // Photoshop supplies layer slots in stacking order. Preserve the
            // direction of the paired dividers, including bottom-up traversal.
            if (first_marker == Kind::raster) first_marker = n.kind;
            if (n.kind == first_marker) ++depth;
            else { need(depth != 0); --depth; }
        }
    }
    need(!depth && raster == pages);
}
inline std::vector<Node> decode(View bytes, uint32_t pages) {
    need(bytes.size() >= 8 && bytes[0]=='Z' && bytes[1]=='X' && bytes[2]=='E' && bytes[3]=='1');
    const auto count = word(bytes.subspan(4));
    bytes = bytes.subspan(8);
    need(count && count <= 65535 && count <= bytes.size()/16);
    std::vector<Node> nodes;
    nodes.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        need(bytes.size() >= 16 && bytes[0] <= 2 && bytes[1] <= 3 && bytes[3] == 0);
        const auto n = word(bytes.subspan(12));
        need(n <= 65535 && n <= bytes.size()-16);
        nodes.push_back({Kind(bytes[0]), bool(bytes[1]&1), bool(bytes[1]&2), bytes[2],
            word(bytes.subspan(4)), word(bytes.subspan(8)),
            std::string(reinterpret_cast<const char*>(bytes.data()+16),n)});
        bytes = bytes.subspan(16+n);
    }
    need(bytes.empty());
    check_nodes(nodes,pages);
    return nodes;
}
inline void validate(View tree, uint32_t pages) { (void)decode(tree,pages); }

inline uint32_t raster_blend(uint32_t key) {
    switch(key) {
        case 0x6d756c20: return 1; // 'mul '
        case 0x7363726e: return 2; // 'scrn'
        case 0x6f766572: return 3; // 'over'
        default: return 0; // Normal and Photoshop-only blends use the normal fallback page.
    }
}
// W314 name records may be physically reordered when Photoshop supplies the
// composite first. Every byte in the ordinary name area belongs to precisely
// one page, independently of that order. In particular a tree cannot silently
// turn into unused name bytes when its required feature bit is lost.
inline void validate_regions(View records,View names,View tree,uint32_t pages) {
    need(pages && pages<=65535 && (records.size()==size_t(pages)*64 || records.size()==size_t(pages+1)*64));
    std::vector<std::pair<uint32_t,uint32_t>> ranges;
    ranges.reserve(records.size()/64);
    for(size_t at=0;at<records.size();at+=64) {
        const uint32_t offset=word(records.subspan(at+40)),size=word(records.subspan(at+44));
        need(offset<=names.size() && size<=names.size()-offset && (size || at==size_t(pages)*64));
        if(size) ranges.emplace_back(offset,size);
    }
    std::sort(ranges.begin(),ranges.end());
    size_t end=0;
    for(auto [offset,size]:ranges) {
        need(offset==end);
        end+=size;
    }
    need(end==names.size());
    if(tree.empty()) return;
    const auto nodes=decode(tree,pages);
    for(size_t slot=0;slot<nodes.size();++slot) {
        const auto& node=nodes[slot];
        if(node.kind!=Kind::raster) continue;
        const auto row=records.subspan(size_t(node.page)*64,64);
        const auto name=names.subspan(word(row.subspan(40)),word(row.subspan(44)));
        const std::string_view disk_name(reinterpret_cast<const char*>(name.data()),name.size());
        if(node.name.empty()) need(disk_name=="Layer "+std::to_string(slot+1));
        else need(disk_name==node.name);
        need(word(row.subspan(24))==uint32_t(node.opacity)*257 &&
             word(row.subspan(28))==raster_blend(node.blend) &&
             word(row.subspan(32))==uint32_t(node.visible));
    }
}
template<class Record> inline View record_bytes(const std::vector<Record>& records) {
    static_assert(sizeof(Record)==64);
    return {reinterpret_cast<const uint8_t*>(records.data()),records.size()*64};
}
}
