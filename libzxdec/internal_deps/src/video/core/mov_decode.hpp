// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "mastering_decode.hpp"
#include "../zxv1_mov_contract_decode.hpp"
#include "../../../include/zx_hw_profile.h"
#include <memory>

namespace zxv1::mov {
using namespace clip;
namespace contract=mov_contract;
using View=std::span<const uint8_t>;
using Tag=std::string_view;

inline uint64_t read(View v,size_t p,size_t n=4){
    require(p<=v.size() && n<=v.size()-p && n<=8,"short MOV field");
    uint64_t x=0;for(auto c:v.subspan(p,n))x=(x<<8)|c;return x;
}
struct Box {Tag name;View data;};
inline Box take(View& v){
    require(v.size()>=8,"short MOV header");auto size=read(v,0);Tag name(reinterpret_cast<const char*>(v.data()+4),4);
    size_t header=8;if(size==1){size=read(v,8,8);header=16;}else if(size==0)size=v.size();
    require(size>=header && size<=v.size(),"invalid MOV extent");
    auto data=v.subspan(header,size-header);v=v.subspan(size);return {name,data};
}
inline View child(View v,Tag name,bool required=true){
    View result;
    while(!v.empty()){
        auto b=take(v);
        if(b.name==name){
            require(!result.data() && (!b.data.empty() || name=="udta"),"duplicate or empty MOV box");
            result=b.data;
        }
    }
    require(!required || result.data(),"missing MOV box");return result;
}
inline uint32_t u32(uint64_t x){require(x<=UINT32_MAX,"MOV field exceeds 32 bits");return uint32_t(x);}
inline uint64_t rescale(uint64_t n,uint32_t scale,uint32_t from){
    require(scale && from && n/from<=UINT64_MAX/scale,"MOV time overflow");
    const uint64_t base=(n/from)*scale;
    const uint64_t rem=n%from;
    require(rem<=(UINT64_MAX-from/2)/scale,"MOV time overflow");
    const uint64_t add=(rem*scale+from/2)/from;
    require(base<=UINT64_MAX-add,"MOV time overflow");
    return base+add;
}
using H=contract::PacketHeader;
inline H header(const Metadata& m){
    H h;h.width=m.width;h.height=m.height;h.layout=contract::layout_from_pix_fmt(m.tags[0],h.bits);
    require(h.layout!=contract::LayoutCode::unknown,"pixel layout outside MOV contract");
    h.full_range=m.tags[1]=="pc";h.alpha_mode=m.tags[6]=="straight"?contract::AlphaMode::straight:
       m.tags[6]=="premultiplied"?contract::AlphaMode::premultiplied:contract::AlphaMode::unknown_or_none;
    h.matrix=m.tags[4]=="bt2020nc"?contract::MatrixCode::bt2020nc:m.tags[4]=="smpte170m"?contract::MatrixCode::smpte170m:
       m.tags[4]=="bt470bg"?contract::MatrixCode::bt470bg:contract::MatrixCode::gbr_or_bt709;
    return h;
}
inline constexpr std::array<Tag,19> prim{"","","","","bt470m","bt470bg","smpte170m","smpte240m","film","bt2020","",
                                 "smpte431","smpte432"};
inline constexpr std::array<Tag,19> trc{"","","","","gamma22","gamma28","smpte170m","smpte240m","linear","log","log_sqrt","iec61966-2-4","bt1361e","iec61966-2-1","bt2020-10","bt2020-12","smpte2084","smpte428","arib-std-b67"};
inline constexpr std::array<Tag,19> mats{"gbr","","","","fcc","bt470bg","smpte170m","smpte240m","ycgco","bt2020nc","bt2020c"};
inline std::string color_name(unsigned id,const auto& table){
    if(id==1)return "bt709";
    return id<table.size() && !table[id].empty()?std::string(table[id]):"unknown";
}
struct Tables {
    View file,st,stsc,sz,co,entry,color;
    Tag fourcc;uint32_t count{},fixed{},scale{},width{},height{},channels{},bits{};bool wide{},audio{};
    int64_t start{};uint32_t pcm_silence{};
    std::vector<View> chunks;std::vector<Time> times;
    Tables(View file_,View tr,uint32_t movie_scale):file(file_){
        auto mdia=child(tr,"mdia");auto md=child(mdia,"mdhd");
        require(!md.empty() && md[0]<=1 && md.size()>=(md[0]?36u:24u),"short MOV mdhd");
        scale=u32(read(md,md[0]?20:12));
        require(scale!=0,"invalid media timescale");st=child(child(mdia,"minf"),"stbl");auto sd=child(st,"stsd");
        require(read(sd,4)==1,"multiple sample descriptions unsupported");auto tail=sd.subspan(8);
        auto desc=take(tail);require(tail.empty(),"extra MOV sample descriptions");entry=desc.data;fourcc=desc.name;
        sz=child(st,"stsz");fixed=u32(read(sz,4));count=u32(read(sz,8));
        require(count && (fixed ? sz.size()==12 && count<=file.size()/fixed : sz.size()==12+4ull*count),"short MOV size table");
        stsc=child(st,"stsc");co=child(st,"co64",false);wide=!co.empty();if(!wide)co=child(st,"stco");
        else require(child(st,"stco",false).empty(),"conflicting MOV chunk offsets");
        audio=fourcc=="in24" || fourcc=="sowt" || fourcc=="lpcm";
        auto edit=child(tr,"edts",false);
        if(!edit.empty()){
            auto el=child(edit,"elst");
            require(el[0]<=1,"unsupported MOV edit version");
            const bool v1=el[0]==1;
            const unsigned edit_entry_width=v1?8:4;
            const auto rows=read(el,4);
            size_t pos=8;
            require(rows && rows<=2 && el.size()==8+rows*(2*edit_entry_width+4),"invalid MOV edit table");
            uint64_t first_duration=0;int64_t first_time=-1;
            for(size_t i=0;i<rows;++i,pos+=2*edit_entry_width+4){
                uint64_t duration=read(el,pos,edit_entry_width),u=read(el,pos+edit_entry_width,edit_entry_width);
                auto time=v1?std::bit_cast<int64_t>(u):int64_t(int32_t(u));
                require(read(el,pos+2*edit_entry_width)==65536,"unsupported MOV edit rate");
                if(i==0){first_duration=duration;first_time=time;}
                if(time==-1){
                    require(i==0 && rows==2,"empty edit must precede a media edit");
                    const uint64_t scaled=rescale(duration,scale,movie_scale);
                    require(scaled<=uint64_t(INT64_MAX),"MOV edit time overflow");
                    start=int64_t(scaled);
                }else{
                    require(time>=0 && start>=INT64_MIN+time,"invalid edit time");
                    start-=time;
                }
                // Recognize the exact tail-then-source edit pattern written
                // above. Legacy empty edits still use the original path.
                if(audio && i==1 && first_time>0 && time==0 && uint64_t(first_time)<count &&
                   rescale(first_duration,scale,movie_scale)==count-uint64_t(first_time) &&
                   rescale(duration,scale,movie_scale)==uint64_t(first_time)){
                    pcm_silence=count-u32(first_time);start=pcm_silence;
                }
            }
        }
        if(fourcc=="lpcm"){
            require(read(entry,8,2)==2 && read(entry,28)==72 && read(entry,44)==0x7f000000,
                    "unsupported LPCM sample entry");
            channels=u32(read(entry,40));bits=u32(read(entry,48));
            require(bits==24 && channels==2 && scale==48000 && read(entry,32,8)==std::bit_cast<uint64_t>(double(scale)) &&
                    read(entry,52)==12 && read(entry,56)==6 && read(entry,60)==1 && fixed==6,
                    "unsupported LPCM format (expected packed signed little-endian 48 kHz stereo 24-bit)");
        }else if(audio){channels=u32(read(entry,16,2));bits=fourcc=="in24"?24:16;
            if(bits==24){
                const size_t audio_hdr=read(entry,8,2)==1?44:28;
                require(entry.size()>=audio_hdr,"short MOV audio sample entry");
                auto ext=entry.subspan(audio_hdr);auto wave=child(ext,"wave",false);
                auto enda=child(wave.empty()?ext:wave,"enda",false);
                little=false; // in24 defaults to big endian without an enda box.
                if(!enda.empty()){
                    require(enda.size()==2 && read(enda,0,2)<=1,"invalid in24 enda byte order");
                    little=enda[1]==1;
                }
            }
        }else{
            require(fourcc=="zxv1" || fourcc=="zxva","unsupported video sample entry");
            width=u32(read(entry,24,2));height=u32(read(entry,26,2));
            require(entry.size()>=78,"short MOV video sample entry");
            color=child(entry.subspan(78),"colr",false);
        }
        require(audio==(read(child(mdia,"hdlr"),8)==0x736f756e),"MOV track type mismatch");
        require(audio || (count<=file.size()/8 && (!fixed || fixed>=8)),"invalid video sample count");
        build_chunks();
        if(!audio) build_time();
        else {
            auto stts=child(st,"stts");
            size_t rows=read(stts,4);
            require(rows && rows<=(stts.size()-8)/8,"short audio time table");
            uint64_t total=0;
            for(size_t j=0;j<rows;++j){
                require(read(stts,12+8*j)==1,"invalid PCM duration");
                total+=read(stts,8+8*j);
            }
            require(total==count,"invalid PCM sample count");
        }
    }
    void remove_pcm_silence(){
        if(!pcm_silence)return;
        require(pcm_silence<=count,"MOV PCM silence exceeds sample count");
        auto bytes=uint64_t(pcm_silence)*channels*(bits/8);
        while(bytes){
            require(!chunks.empty(),"MOV PCM silence exceeds audio chunks");
            const auto part=chunks.back();
            const auto n=size_t(std::min<uint64_t>(bytes,part.size()));
            require(std::ranges::all_of(part.last(n),[](uint8_t byte){return byte==0;}),"nonzero PCM edit silence");
            if(n==part.size())chunks.pop_back();else chunks.back()=part.first(part.size()-n);
            bytes-=n;
        }
        count-=pcm_silence;
    }
    bool little=true;
    void build_chunks(){
        uint32_t groups=u32(read(stsc,4)),nc=u32(read(co,4));size_t pos=0,group=0;
        require(groups && groups<=(stsc.size()-8)/12 && nc && nc<=(co.size()-8)/(wide?8:4) && read(stsc,8)==1,"invalid MOV chunk map");
        for(size_t i=1;i<groups;++i){
            const auto first=read(stsc,8+12*i);
            require(first>read(stsc,8+12*(i-1)) && first<=nc,"invalid MOV first_chunk");
        }
        const uint64_t chunk_elems=(audio && fixed)?uint64_t(nc):uint64_t(count);
        const uint64_t time_elems=audio?0ull:uint64_t(count);
        // Include the temporary extent list used for overlap validation.
        const uint64_t table_bytes=2*chunk_elems*sizeof(View)+time_elems*sizeof(Time);
        require(chunk_elems<=(64ull<<20) && zx_hw::memory_profile().fits(table_bytes),
                "MOV sample tables exceed available memory budget");
        chunks.reserve(static_cast<size_t>(chunk_elems));
        for(uint32_t c=0;c<nc;++c){
            if(group+1<groups && read(stsc,8+12*(group+1))==c+1)++group;
            uint32_t n=u32(read(stsc,12+12*group));
            require(n && n<=count-pos && read(stsc,16+12*group)==1,"invalid MOV samples per chunk");
            auto off=read(co,8+size_t(c)*(wide?8:4),wide?8:4);
            auto push=[&](uint64_t bytes){require(bytes && off<=file.size() && bytes<=file.size()-off,"invalid MOV sample extent");
                chunks.push_back(file.subspan(off,bytes));off+=bytes;};
            if(audio && fixed){require(fixed==channels*(bits/8),"invalid PCM frame width");push(uint64_t(n)*fixed);pos+=n;}
            else for(uint32_t k=0;k<n;++k,++pos)push(fixed?fixed:read(sz,12+4*pos));
        }
        require(pos==count && group+1==groups,"incomplete chunk table");
    }
    void build_time(){
        times.resize(count);auto stts=child(st,"stts");size_t i=0;int64_t dts=start;
        auto expand=[&](View table,auto apply){
            size_t rows=read(table,4);require(table.size()==8+rows*8,"short time table");i=0;
            for(size_t r=0;r<rows;++r){auto n=read(table,8+r*8);auto value=u32(read(table,12+r*8));
                require(n && n<=count-i,"wrong time table sample count");for(size_t k=0;k<n;++k)apply(i++,value);}
            require(i==count,"incomplete time table");
        };
        expand(stts,[&](size_t j,uint32_t d){require(dts<=INT64_MAX-d,"time overflow");times[j]={dts,d};dts+=d;});
        auto ctts=child(st,"ctts",false);if(!ctts.empty())require(ctts[0]<=1,"unsupported composition time version");
        if(!ctts.empty())expand(ctts,[&](size_t j,uint32_t off){
            auto shift=ctts[0]?int64_t(int32_t(off)):int64_t(off);
            require(shift>=0?times[j].pts<=INT64_MAX-shift:times[j].pts>=INT64_MIN-shift,"PTS overflow");
            times[j].pts+=shift;});
    }
};
inline H cookie_header(const Tables& t){
    require(t.entry.size()>=78 && !t.chunks.empty(),"short MOV video sample entry");
    H h;auto cookie=child(t.entry.subspan(78),"zxvC",false);auto first=t.chunks.front();
    if(cookie.size()){
        require(cookie.size()==16 && !std::memcmp(cookie.data(),"ZXVC",4),"invalid zxvC cookie");
        require(contract::parse_cookie(cookie,h),"invalid MOV cookie fields");
    }else require(contract::parse_header(first,h),"raw MOV samples require zxvC");
    require(h.width==t.width && h.height==t.height && h.has_alpha()==(t.fourcc=="zxva"),"sample description mismatch");
    return h;
}
inline std::string textfield(View& v){
    auto prefix=v.first(std::min(v.size(),size_t(256)));
    auto end=std::find(prefix.begin(),prefix.end(),0);require(end!=prefix.end(),"unterminated MOV label");
    std::string s(v.begin(),end);v=v.subspan(s.size()+1);return s;
}
inline uint64_t pop(View& v,unsigned n){auto x=read(v,0,n);v=v.subspan(n);return x;}

// Shared by direct reads and the CLI demultiplexer. No output or encoder dependencies.
struct Index {
    Metadata meta;
    master::Manifest mastering;
    std::unique_ptr<Tables> video;
    std::vector<Tables> pcm;

    void parse(View data){
        // Compressed payloads remain views into the reader's immutable mapping.
        std::vector<View> media;
        auto boxes=data;
        while(!boxes.empty()){
            auto b=take(boxes);
            if(b.name=="mdat")media.push_back(b.data);
            require(b.name!="moof","fragmented MOV unsupported");
        }
        require(!media.empty(),"missing MOV media");
        auto moov=child(data,"moov");auto mv=child(moov,"mvhd");
        require(!mv.empty() && mv[0]<=1 && mv.size()>=(mv[0]?112u:100u),"short MOV mvhd");
        auto movie_scale=u32(read(mv,mv[0]?20:12));
        require(movie_scale,"missing MOV timescale");
        auto it=moov;while(!it.empty()){
            auto b=take(it);if(b.name!="trak")continue;
            auto md=child(b.data,"mdia");auto h=child(md,"hdlr");auto kind=read(h,8);
            if(kind==0x76696465){require(!video,"multiple video tracks");video=std::make_unique<Tables>(data,b.data,movie_scale);}
            else if(kind==0x736f756e){
                require(pcm.size()<master::max_tracks,"too many PCM tracks");
                pcm.emplace_back(data,b.data,movie_scale);
            }
        }
        require(bool(video),"missing ZX video track");auto& t=*video;
        std::vector<View> extents;
        auto check=[&](const Tables& track){
            for(auto sample:track.chunks){
                auto it=std::upper_bound(media.begin(),media.end(),sample.data(),
                    [](const uint8_t* p,View v){return p<v.data();});
                require(it!=media.begin(),"sample before mdat");
                --it;
                require(sample.data()+sample.size()<=it->data()+it->size(),"sample outside mdat");
                extents.push_back(sample);
            }
        };
        check(t);
        for(auto& a:pcm)check(a);
        auto before=[](View a,View b){return a.data()<b.data();};
        if(!std::is_sorted(extents.begin(),extents.end(),before))std::sort(extents.begin(),extents.end(),before);
        for(size_t i=1;i<extents.size();++i)
            require(extents[i-1].data()+extents[i-1].size()<=extents[i].data(),"overlapping MOV samples");
        auto h=cookie_header(t);
        auto& m=meta;m.width=h.width;m.height=h.height;m.time_num=1;m.time_den=t.scale;
        m.tags={contract::pix_fmt_name(h.layout,h.bits),h.full_range?"pc":"tv","unknown","unknown",
            h.is_yuv()?"bt709":"gbr","unknown",!h.has_alpha()?"none":h.alpha_mode==contract::AlphaMode::straight?"straight":
            h.alpha_mode==contract::AlphaMode::premultiplied?"premultiplied":"unknown"};
        if(t.color.size()>=10 && (read(t.color,0)==0x6e636c63 || read(t.color,0)==0x6e636c78)){
            m.tags[2]=color_name(unsigned(read(t.color,4,2)),prim);m.tags[3]=color_name(unsigned(read(t.color,6,2)),trc);
            m.tags[4]=color_name(unsigned(read(t.color,8,2)),mats);
        }
        auto& manifest=mastering;for(auto& a:pcm){
            a.remove_pcm_silence();
            manifest.tracks.push_back({a.scale,a.channels,a.bits,a.start,a.count,0,a.channels==1?"mono":a.channels==2?"stereo":"unknown"});
        }
        auto labels=child(child(moov,"udta",false),"zxMd",false);
        if(!labels.empty()){
            m.time_num=u32(pop(labels,4));for(auto& label:m.tags)label=textfield(labels);
            require(header(m)==h,"MOV metadata and cookie disagree");
            auto& tc=manifest.tc;
            tc.rate_num=u32(pop(labels,4));tc.rate_den=u32(pop(labels,4));tc.start_frame=u32(pop(labels,4));
            const auto drop=pop(labels,4);require(drop<=1,"invalid MOV timecode flag");tc.drop=drop!=0;
            manifest.reel=textfield(labels);require(pop(labels,4)==pcm.size(),"PCM track count mismatch");
            for(auto& a:manifest.tracks){a.start_sample=std::bit_cast<int64_t>(pop(labels,8));a.layout=textfield(labels);}
            require(labels.empty(),"trailing MOV metadata");
        }
        m.describe_layout();
        if(!manifest.empty())master::validate(manifest);
        else require(!manifest.tc.rate_den && !manifest.tc.start_frame && !manifest.tc.drop,
                     "invalid empty timecode");
        for(size_t i=0;i<pcm.size();++i){
            uint64_t remaining=manifest.tracks[i].bytes();
            for(auto part:pcm[i].chunks){
                require(part.size()<=remaining,"invalid PCM extent");
                remaining-=part.size();
            }
            require(!remaining,"incomplete PCM track");
        }
        for(size_t i=0;i<t.count;++i){
            auto& chunk=t.chunks[i];if(contract::has_packet_header(chunk)){
                H sh;require(contract::parse_header(chunk,sh) && sh==h,"conflicting MOV sample header");
                chunk=chunk.subspan(contract::kPacketHeaderBytes);
            }
            require(chunk.size()>=8 && chunk[4]==m.planes.size() && chunk[5]==m.bits &&
                    ((!std::memcmp(chunk.data(),"ZIF",3) && chunk[3]>='1' && chunk[3]<='3') ||
                     (!std::memcmp(chunk.data(),"ZVL",3) && (chunk[3]=='1' || chunk[3]=='2'))) &&
                    chunk.size()<=m.frame_bytes+65536,"invalid ZX frame payload");
            auto& time=t.times[i];require(time.pts%m.time_num==0 && time.duration%m.time_num==0,"inexact video time base");
            time.pts/=m.time_num;time.duration/=m.time_num;
        }
    }
};
} // namespace zxv1::mov
