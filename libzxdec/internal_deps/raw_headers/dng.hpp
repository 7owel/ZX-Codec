// SPDX-License-Identifier: Apache-2.0
// This product includes DNG technology under license by Adobe.
#pragma once
#include "base.hpp"
#include "common/raw_lut.hpp"
#include <map>
#include <functional>
#include <set>
namespace rw {
struct InvalidTable : std::runtime_error { using std::runtime_error::runtime_error; };
struct Tag {uint16_t kind=0;uint32_t count=0,entry=0,at=0;};
struct Block {uint32_t x,y,w,h,plane;};
struct Dng {
    uint64_t fileSize{};
    std::function<void(uint64_t,std::span<Byte>)> source;
    View file; bool little=true,legacy=false,tiled=false,planar=false;
    uint32_t w=0,h=0,ch=1,bits=16,photo=0,compression=1,tw=0,th=0,fill=1;
    uint32_t columns=0,rows=0;double black=0,white=0;
    std::array<Byte,4> cfa{0,1,1,2};
    uint32_t previewOffset=0,previewLength=0;
    struct Link{uint32_t target,at;unsigned width;bool auxiliary=false;};
    uint32_t primary=0;std::vector<Link> incoming;
    std::map<uint16_t,Tag> tags,rootTags;
    std::vector<uint32_t> offsets,counts;
    static unsigned unit(unsigned t){static constexpr unsigned sizes[]={0,1,1,2,4,8,1,1,2,4,8,4,8,4,2,0,8,8,8};return t<std::size(sizes)?sizes[t]:0;}
    uint32_t get(size_t p,unsigned n)const {
        bounds(p,n,fileSize);uint32_t v=0;
        std::array<Byte,4> data{};
        if(source)source(p,std::span(data).first(n));else std::copy_n(file.data()+p,n,data.data());
        for(unsigned j=0;j<n;j++)v|=uint32_t(data[j])<<(8*(little?j:n-1-j));
        return v;
    }
    uint32_t val(const Tag &t,size_t index=0)const {
        need(index<t.count,"TIFF array index out of range");unsigned n=unit(t.kind);
        need(n==1||n==2||n==4,"invalid TIFF integer field");
        return get(t.at+index*n,n);
    }
    uint32_t scalar(uint16_t id,uint32_t fallback)const {auto i=tags.find(id);return i==tags.end()?fallback:val(i->second);}
    double numeric(uint16_t id,double fallback)const {
        auto i=tags.find(id);if(i==tags.end())return fallback;auto t=i->second;
        if(t.kind==5){auto den=get(size_t(t.at)+4,4);return den?double(get(t.at,4))/den:fallback;}
        if(t.kind==1||t.kind==3||t.kind==4)return val(t);
        return fallback;
    }
    std::vector<uint32_t> values(uint16_t id)const{
        auto i=tags.find(id);need(i!=tags.end(),"missing required TIFF field");const Tag &t=i->second;
        std::vector<uint32_t> r(t.count);for(size_t j=0;j<r.size();j++)r[j]=val(t,j);return r;
    }
    explicit Dng(View v):fileSize(v.size()),file(v) {parse();}
    Dng(uint64_t size,std::function<void(uint64_t,std::span<Byte>)> read)
        :fileSize(size),source(std::move(read)){parse();}
    void parse(){
        bounds(0,8,fileSize);const auto order=get(0,1);little=order=='I';need((little||order=='M')&&get(1,1)==order,"invalid TIFF endian marker");
        need(get(2,2)==42,"classic TIFF/DNG required");
        std::vector<Link> queue{{get(4,4),4,4}};std::set<uint32_t> seen;
        uint64_t best=0;bool dng=false;LutScan lut;
        for(size_t k=0;k<queue.size();k++){
            uint32_t off=queue[k].target;if(!off||!seen.insert(off).second)continue;
            need(seen.size()<65536,"too many IFDs");uint32_t n=get(off,2);
            bounds(uint64_t(off)+2,12ull*n+4,fileSize);u32(uint64_t(off)+2+12ull*n);
            std::map<uint16_t,Tag> curr;
            for(uint32_t i=0;i<n;i++){
                uint32_t e=off+2+12*i;uint16_t id=uint16_t(get(e,2)),type=uint16_t(get(e+2,2));uint32_t count=get(e+4,4);
                auto size=uint64_t(unit(type))*count;
                uint32_t at=size>4?get(e+8,4):e+8;
                if(id==50712){
                    lut.observe(off,type,count,uint64_t(at)+size<=fileSize);
                    if(lut.error)continue;
                }
                if(!size)continue;
                bounds(at,size,fileSize);
                if(id==330 || LutScan::auxiliary_link(id))need(!curr.contains(id),"duplicate IFD pointer");
                curr[id]={type,count,e,at};
            }
            const bool auxiliary=queue[k].auxiliary;
            const auto next=off+2+12*n;
            if(k==0)rootTags=curr;
            if(auto i=curr.find(50706);!auxiliary&&i!=curr.end()){dng=true;if(i->second.count>=2)legacy=(val(i->second)==1&&val(i->second,1)==0);}
            auto sub=curr.find(330);if(sub!=curr.end())for(uint32_t j=0;j<sub->second.count;j++){
                need(queue.size()<65536,"too many IFD pointers");
                auto width=unit(sub->second.kind);queue.push_back({val(sub->second,j),sub->second.at+j*width,width,auxiliary});
            }
            queue.push_back({get(next,4),next,4,auxiliary});
            for(const auto& [id,t]:curr)if(LutScan::auxiliary_link(id)){
                need(t.count==1 && (t.kind==3 || t.kind==4 || t.kind==13),"invalid EXIF directory pointer");
                queue.push_back({val(t),t.at,unit(t.kind),true});
            }
            if(auxiliary)continue;
            auto ph=curr.find(262);
            auto consider=[&](uint16_t offsetTag,uint16_t lengthTag){
                if(!curr.count(offsetTag)||!curr.count(lengthTag))return;
                auto ot=curr.at(offsetTag),lt=curr.at(lengthTag);if(ot.count!=1||lt.count!=1)return;
                auto off=val(ot),len=val(lt);
                if(!source&&len>previewLength&&uint64_t(off)+len<=file.size()&&len>2&&file[off]==255&&file[off+1]==216){
                    previewOffset=off;previewLength=len;
                }
            };
            consider(513,514);
            if(ph!=curr.end()&&val(ph->second)!=32803&&val(ph->second)!=34892&&curr.count(259)&&val(curr.at(259))==7)consider(273,279);
            if(ph==curr.end() || (!curr.count(256)) || (!curr.count(257)))continue;
            auto p=val(ph->second);if(p!=32803&&p!=34892)continue;
            if(curr.count(254) && (val(curr.at(254))&1))continue;
            uint64_t area=uint64_t(val(curr.at(256)))*val(curr.at(257));
            if(area>best){best=area;primary=off;tags=std::move(curr);}
        }
        need(dng&&best,"missing DNG version or primary CFA / LinearRaw IFD");
        for(auto link:queue)if(!link.auxiliary && link.target==primary)incoming.push_back(link);
        w=scalar(256,0);h=scalar(257,0);ch=scalar(277,1);sample_count(w,h,ch);
        photo=scalar(262,0);bits=scalar(258,1);compression=scalar(259,1);fill=scalar(266,1);
        need(bits==10||bits==12||bits==14||bits==16,"unsupported storage bit depth");
        for(auto b:values(258))need(b==bits,"mixed component precision unsupported");
        if(tags.count(339))for(auto s:values(339))need(s==1,"unsigned integer DNG required");
        need(compression==1||compression==7,"only uncompressed and SOF3 DNG input supported");
        uint32_t pc=scalar(284,1);need(pc==1||pc==2,"invalid planar configuration");planar=(pc==2 && ch>1);
        need((fill==1||fill==2)&&scalar(317,1)==1&&scalar(50975,1)==1,"unsupported TIFF bit order, predictor or DNG row interleave");
        if(tags.count(50974))for(auto s:values(50974))need(s==1,"DNG sub-tile blocking unsupported");
        if(photo==32803){
            need(ch==1&&scalar(50711,1)==1,"rectangular Bayer CFA required");
            need(values(33421)==std::vector<uint32_t>({2,2}),"only 2x2 CFA supported");
            auto pattern=values(33422),colors=tags.count(50710)?values(50710):std::vector<uint32_t>{0,1,2};
            need(pattern.size()==4,"invalid CFA pattern");
            for(int i=0;i<4;i++){need(pattern[i]<colors.size()&&colors[pattern[i]]<=2,"non-RGB CFA");cfa[i]=Byte(colors[pattern[i]]);}
            need(std::count(cfa.begin(),cfa.end(),0)==1&&std::count(cfa.begin(),cfa.end(),1)==2&&
                (cfa[0]==1)==(cfa[3]==1),"unsupported Bayer layout");
        }
        black=numeric(50714,0);white=numeric(50717,(1u<<bits)-1);
        tiled=tags.count(324)!=0;tw=tiled?scalar(322,0):w;th=tiled?scalar(323,0):std::min(h,scalar(278,h));
        columns=ceildiv(w,tw);rows=ceildiv(h,th);
        offsets=values(tiled?324:273);counts=values(tiled?325:279);
        need(offsets.size()==uint64_t(columns)*rows*(planar?ch:1)&&counts.size()==offsets.size(),"inconsistent TIFF strip / tile counts");
        if(const char* issue=lut.problem(queue.front().target,primary))throw InvalidTable(issue);
        if(lut.owner){
            const auto& table=(lut.owner==primary?tags:rootTags).at(50712);
            const uint64_t end=uint64_t(table.at)+2ull*table.count;
            for(size_t i=0;i<offsets.size();++i)
                if(end>offsets[i] && table.at<uint64_t(offsets[i])+counts[i])
                    throw InvalidTable("invalid DNG LinearizationTable: payload overlaps sensor strip");
        }
    }
    
    
    
    
    
    
    
    
    
};

struct Skeleton {Bytes bytes;size_t end=0;};
inline Skeleton skeleton(View meta){
    Cursor c{meta};auto size=c.i(),n=c.i();need(size>=8&&n&&n<=c.v.size()/8,"invalid DNG metadata envelope");
    std::vector<std::pair<uint32_t,uint32_t>> holes;
    uint64_t previous=0,total=0;
    for(unsigned i=0;i<n;i++){auto off=c.i(),len=c.i();bounds(off,len,size);need(off>=previous&&len,"bad metadata holes");
        previous=uint64_t(off)+len;total+=len;holes.emplace_back(off,len);}
    need(size-total==c.v.size()-c.pos,"metadata size mismatch");
    size_t last=previous==size?holes.back().first:size;
    // No original pixel allocation is necessary for a prefix-only DNG.
    Skeleton s{Bytes(last,0),last};previous=0;
    auto copy=[&](size_t end){auto v=c.take(end-size_t(previous));if(v.size())std::memcpy(s.bytes.data()+previous,v.data(),v.size());};
    for(auto [off,len]:holes){copy(off);previous=uint64_t(off)+len;}copy(size);c.end();return s;
}

}

