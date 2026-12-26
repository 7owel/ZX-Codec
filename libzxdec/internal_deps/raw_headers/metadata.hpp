// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "dng.hpp"
namespace rw {
// The plain companion is literally the concatenation of the original non-CFA
// ranges. Most cameras describe their strips before the first pixel. Some put
// the IFD directly after a single run of sensor bytes starting at offset 8.
inline Bytes layout_header(const Dng& d, size_t plain_size) {
    std::vector<std::pair<uint32_t,uint32_t>> ranges;
    uint64_t original = plain_size;
    for (size_t i=0;i<d.offsets.size();++i) {
        ranges.emplace_back(d.offsets[i],d.counts[i]);
        original += d.counts[i];
    }
    std::sort(ranges.begin(),ranges.end());
    std::vector<std::pair<uint32_t,uint32_t>> merged;
    for (auto [off,len]:ranges) {
        bounds(off,len,original);
        need(len!=0,"empty CFA segment");
        if (!merged.empty()) {
            auto& [last,n]=merged.back();
            auto end=uint64_t(last)+n;
            need(off>=end,"overlapping CFA segments");
            if (off==end) { n=u32(uint64_t(n)+len); continue; }
        }
        merged.emplace_back(off,len);
    }
    TiffBuffer out;out.i(u32(original));out.i(u32(merged.size()));
    for (auto [off,n]:merged) {out.i(off);out.i(n);}
    return std::move(out.data);
}
inline bool indexed_meta(View m) {
    return m.size()>=4 && std::memcmp(m.data(),"ZM03",4)==0;
}
inline uint32_t first_ifd(View v) {
    bounds(0,8,v.size());
    need((v[0]=='I'||v[0]=='M')&&v[0]==v[1],"invalid camera template");
    uint32_t p=0;for(unsigned j=0;j<4;++j)p|=uint32_t(v[4+j])<<(8*(v[0]=='I'?j:3-j));
    return p;
}
template<class F> auto visit_plain(View plain, F read) {
    const uint32_t root=first_ifd(plain);
    if (uint64_t(root)+2<=plain.size()) return read(Dng(plain));
    need(root>=8 && uint64_t(root)+plain.size()-8<=(1ull<<31),"unsupported trailing camera directory");
    Bytes expanded(root+plain.size()-8,0);
    std::copy_n(plain.begin(),8,expanded.begin());
    std::copy(plain.begin()+8,plain.end(),expanded.begin()+root);
    Dng d(expanded);
    auto header=layout_header(d,plain.size());
    Cursor cur{header};auto size=cur.i();auto count=cur.i();
    need(size==expanded.size()&&count==1&&cur.i()==8&&cur.i()==root-8,"ambiguous trailing camera directory");
    return read(d);
}

inline Bytes export_template(View m) {
    if (indexed_meta(m)) return Bytes(m.begin()+4,m.end());
    auto head=visit_plain(m,[&](const Dng& view){return layout_header(view,m.size());});
    head.insert(head.end(),m.begin(),m.end());
    return head;
}
}

