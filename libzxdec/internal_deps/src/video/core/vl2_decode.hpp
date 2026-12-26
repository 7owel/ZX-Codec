// SPDX-License-Identifier: Apache-2.0
#include "vl2_common.hpp"
namespace vl2 {
#include "vl2_groups_decode.hpp"
#include "vl2_dct_decode.hpp"

void decode(std::span<const Byte> packet,const std::vector<Plane>& planes,unsigned bits,
            std::span<Byte> raw,unsigned workers,DecodeStats* stats,bool stream_output,FrameDecodeScratch* owned) {
    if(planes.size()>4 || packet.size()<8+plane_entry*planes.size() ||
       std::memcmp(packet.data(),"ZVL2",4) || packet[4]!=planes.size() || packet[5]!=bits ||
       (packet[6]!=1 && packet[6]!=2)) fail("invalid ZVL2 header");
    const auto profile=Profile(packet[7]);
    const bool v2=packet[6]==2;
    if(profile==Profile::alpha)
        unsupported("ZVL2 alpha/surface/matte layout is not enabled in public libzxdec");
    if(v2 && (bits!=10 || profile==Profile::edit || !color444(planes))) fail("invalid ZVL2 v2 layout");
    if(!accepts(planes,bits,profile)) fail("unsupported ZVL2 stream layout");
    size_t total;const auto shapes=plane_layouts(planes,bits,total);
    if(raw.size()!=total) fail("ZVL2 destination size mismatch");
    struct Channel {const Byte* src;Byte* dst;size_t n,stored;unsigned coded;};
    std::array<Channel,4> channels{};
    size_t offset=0,pos=8+plane_entry*planes.size();
    const bool alpha=profile==Profile::alpha;
    (void)alpha;
    for(size_t i=0;i<planes.size();++i) {
        const auto* entry=packet.data()+8+i*plane_entry;
        const size_t n=get32(entry+1),stored=get32(entry+5);
        const unsigned mode=entry[0];
        const uint64_t limit=groups::maximum(cosine::groups(shapes[i]));
        if(mode==3 || (v2 && mode>=32 && mode<=95))
            unsupported("unsupported legacy ZVL2 plane layout");
        if((mode!=14 && !(v2 && mode>=96 && mode<=159)) || !n || !stored || stored>packet.size()-pos || n>limit)
            fail("invalid ZVL2 plane directory");
        channels[i]={packet.data()+pos,raw.data()+offset,n,stored,entry[0]};
        pos+=stored;offset+=shapes[i].raw_size;
    }
    if(pos!=packet.size()) fail("trailing ZVL2 frame data");
    std::array<DecodeStats,4> stages{};
    const auto run=[&](size_t i) {
        using Clock=std::chrono::steady_clock;
        auto start=stats?Clock::now():Clock::time_point{};
        const auto& c=channels[i];const Byte* data=c.src;
        const auto budget=plane_budget(workers,i,planes.size());
        groups::Reader bands;
        ZXV1_FRAME_SCRATCH FrameDecodeScratch local;
        auto& scratch = owned ? *owned : local;
        (void)data;
        if(c.coded) {
            auto* ctx=scratch.decompressor();
            bands.open(cosine::groups(shapes[i]),c.src,c.stored,c.n,ctx,scratch.bands);
        }
        if(stats) {auto now=Clock::now();stages[i].entropy_ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now-start).count();start=now;}
        if(v2) cosine::decode(shapes[i],bands,cosine::grade_table(i>0,c.coded==14?0:c.coded-96),c.dst,stream_output,budget,scratch.dc);
        else cosine::decode(shapes[i],bands,cosine::Quant(profile==Profile::grade,i>0,false),c.dst,stream_output,budget,scratch.dc);
        if(stats) stages[i].transform_ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
    };
    if(workers<=1) for(size_t i=0;i<planes.size();++i) run(i);
    else {
        const auto lanes=std::min<size_t>(workers,planes.size());
        std::array<std::exception_ptr,4> errors{};
        auto work=[&](size_t lane) {
            try { for(size_t i=lane;i<planes.size();i+=lanes) run(i); }
            catch (...) { errors[lane]=std::current_exception(); }
        };
        {
            std::vector<zxv1::JoiningThread> jobs;
            jobs.reserve(lanes-1);
            for(size_t lane=1;lane<lanes;++lane) jobs.emplace_back([&,lane]{work(lane);});
            work(0);
        }
        for(size_t lane=0;lane<lanes;++lane) if(errors[lane]) std::rethrow_exception(errors[lane]);
    }
    if(stats) for(const auto& s:stages){stats->entropy_ns+=s.entropy_ns;stats->transform_ns+=s.transform_ns;}
}
} // namespace vl2
