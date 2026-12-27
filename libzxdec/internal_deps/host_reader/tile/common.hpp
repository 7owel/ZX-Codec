// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "zxil_v2.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <cmath>
#include "desktop_vector.hpp"
#include "common/half.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace zx {
namespace fs=std::filesystem;
using Byte=uint8_t;
using Bytes=std::vector<Byte>;
using View=std::span<const Byte>;
using u32=uint32_t;
using u64=uint64_t;
inline void need(bool ok,const char *msg){if(!ok) throw std::runtime_error(msg);}
inline fs::path path(const char *s){
    need(s && *s,"Empty path");
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(s)));
}
inline std::string utf8(const fs::path& p){ auto s=p.u8string();return {s.begin(),s.end()}; }
inline size_t mul(size_t a,size_t b){
    need(!b || a<=SIZE_MAX/b,"Image or directory exceeds address space");return a*b;
}
inline size_t raster_size(u32 w,u32 h,u32 ch,u32 typ){
    return mul(mul(w,h),ch*(typ==ZXIL_U8?1u:2u));
}
inline u32 half(u32 n){return n/2+n%2;}
inline u32 grid(u32 n,u32 t){return 1+(n-1)/t;}
inline u32 levels(u32 w,u32 h){
    u32 n=1;
    while(std::max(w,h)>512){w=half(w);h=half(h);++n;}
    return n;
}
#ifdef _WIN32
inline bool valid_name(const std::string& s){
    return s.empty() || (s.size()<=65535 && s.find('\0')==s.npos &&
           MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0)>0);
}
struct Handle {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~Handle(){ if(h && h!=INVALID_HANDLE_VALUE) CloseHandle(h); }
    Handle()=default;
    Handle(const Handle&)=delete;
};
struct Mapping {
    Handle file,map;
    const Byte *pixels=nullptr;
    size_t size=0;
    explicit Mapping(const fs::path& p){
        file.h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL,nullptr);
        LARGE_INTEGER length{};
        need(file.h!=INVALID_HANDLE_VALUE && GetFileSizeEx(file.h,&length) && length.QuadPart>0,
             "Cannot open source raster");
        size=size_t(length.QuadPart);
        map.h=CreateFileMappingW(file.h,nullptr,PAGE_READONLY,0,0,nullptr);
        need(map.h!=nullptr,"Cannot map source raster");
        pixels=static_cast<const Byte*>(MapViewOfFile(map.h,FILE_MAP_READ,0,0,0));
        need(pixels!=nullptr,"Cannot map source pixels");
    }
    ~Mapping(){if(pixels)UnmapViewOfFile(pixels);}
};
#else
inline bool valid_name(const std::string& s){
    if(s.empty())return true;
    if(s.size()>65535)return false;
    for(size_t i=0;i<s.size();){
        const auto head=Byte(s[i++]);
        if(head<128){if(head==0)return false;continue;}
        const unsigned tail=head>=0xf0?3:head>=0xe0?2:1;
        if(head<0xc2 || head>0xf4 || tail>s.size()-i)return false;
        unsigned value=head&(0x7fu>>(tail+1));
        for(unsigned n=0;n<tail;++n){
            const auto next=Byte(s[i++]);
            if((next&0xc0)!=0x80)return false;
            value=(value<<6)|(next&0x3f);
        }
        constexpr unsigned minima[]{0,0x80,0x800,0x10000};
        if(value<minima[tail] || value>0x10ffff || (value>=0xd800 && value<=0xdfff))return false;
    }
    return true;
}
struct Handle {
    int fd=-1;
    ~Handle(){ if(fd>=0) ::close(fd); }
    Handle()=default;
    Handle(const Handle&)=delete;
};
struct Mapping {
    Handle file;
    const Byte *pixels=nullptr;
    size_t size=0;
    explicit Mapping(const fs::path& p){
        file.fd=::open(p.c_str(),O_RDONLY);
        struct stat st{};
        need(file.fd>=0 && ::fstat(file.fd,&st)==0 && st.st_size>0,"Cannot open source raster");
        size=size_t(st.st_size);
        void* m=::mmap(nullptr,size,PROT_READ,MAP_PRIVATE,file.fd,0);
        need(m!=MAP_FAILED,"Cannot map source pixels");
        pixels=static_cast<const Byte*>(m);
    }
    ~Mapping(){if(pixels)::munmap(const_cast<Byte*>(pixels),size);}
};
#endif
inline Bytes file_bytes(const fs::path& p){
    std::ifstream f(p,std::ios::binary|std::ios::ate);
    need(bool(f),"Cannot read sidecar");auto n=f.tellg();
    need(n>=0 && n<=64ll*1024*1024,"Invalid sidecar length");Bytes b(static_cast<size_t>(n));
    f.seekg(0);if(n)need(bool(f.read((char*)b.data(),n)),"Short sidecar");return b;
}
struct Page {
    zxil_layer a{};
    std::string name;
    const Byte *pixels=nullptr;
};
struct Input {
    u32 w=0,h=0,n=0,preview=0;
    Bytes icc;
    zx_image_metadata display_metadata{};
    std::vector<Page> pages;
    std::vector<std::unique_ptr<Mapping>> maps;
};
inline void validate_page(const Page& p,bool preview){
    const auto& a=p.a;
    need(a.width && a.height && a.width<=INT32_MAX && a.height<=INT32_MAX,"Invalid raster extent");
    need((a.channels==1 || a.channels==3 || a.channels==4) && a.sample>=1 && a.sample<=3 &&
         (a.sample!=ZXIL_F16 || a.channels==4),"Unsupported sample layout");
    need(a.opacity<=65535 && a.blend<=3 && a.visible<=1 && valid_name(p.name) &&
         (preview || !p.name.empty()),"Invalid layer metadata");
    if(preview)need(!a.x && !a.y,"Preview must start at the origin");
}
// Sync on return. At most N-1 helper threads plus the calling thread execute work.
template<class F> void parallel(u32 count,u32 workers,F fn){
    need(workers>=1 && workers<=4,"Use 1 to 4 workers");
    if(workers==1 || count<=1){for(u32 i=0;i<count;++i)fn(i);return;}
    std::atomic<u32> next{0};std::exception_ptr error;std::mutex guard;
    auto work=[&]{
        try{for(;;){auto i=next.fetch_add(1);if(i>=count)break;fn(i);}}
        catch(...){next.store(count);std::lock_guard lock(guard);if(!error)error=std::current_exception();}
    };
    {
        struct JoinGuard {
            std::vector<std::thread> threads;
            ~JoinGuard() noexcept {
                for (auto& t : threads) {
                    if (t.joinable()) t.join();
                }
            }
        } pool;
        const u32 helpers = std::min(count, workers) - 1;
        pool.threads.reserve(helpers);
        try {
            for (u32 i = 0; i < helpers; ++i) pool.threads.emplace_back(work);
        } catch (...) {
            next.store(count);
            throw;
        }
        work();
    }
    if(error)std::rethrow_exception(error);
}
template<class T> inline T load_sample(const Byte *p){
    T sample;
    std::memcpy(&sample,p,sizeof(T));
    return sample;
}
struct Packed {u32 mode=0;Bytes bytes;};
struct Window {
    u32 x0,y0,x1,y1;
    Byte* dst;
    size_t stride;
};
struct TileScratch {
    Bytes tile, work, widths, small, spectral, spectral_ref;
    std::vector<Byte> rows8;
    std::vector<uint16_t> rows16;
    Bytes model;
    std::vector<int> anchor_rows;
    void* decoder=nullptr;
    TileScratch()=default;
    TileScratch(const TileScratch&)=delete;
    ~TileScratch();
};
void decode_window(u32 mode,View packed,u32 w,u32 h,u32 ch,u32 typ,const Window& win,TileScratch& scratch);
void set_tile_error(const char* message) noexcept;

}

