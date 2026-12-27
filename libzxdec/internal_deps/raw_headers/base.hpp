// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "desktop_vector.hpp"

namespace rw {
using Byte = uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;
using Words = std::vector<uint16_t>;
using Path = std::filesystem::path;
inline void need(bool ok, const char* message) { if(!ok) throw std::runtime_error(message); }
inline void bounds(uint64_t off, uint64_t count, uint64_t size) {
    need(off <= size && count <= size-off, "byte range outside input");
}
inline uint32_t u32(uint64_t v) {need(v<=UINT32_MAX,"classic TIFF / format size exceeded"); return uint32_t(v);}
inline uint32_t ceildiv(uint32_t a,uint32_t b) {need(b!=0,"zero divisor");return a/b+(a%b!=0);}
struct Cursor {
    View v; size_t pos=0;
    View take(size_t n) {bounds(pos,n,v.size());auto s=v.subspan(pos,n);pos+=n;return s;}
    uint8_t b(){return take(1)[0];}
    uint16_t h(){auto a=take(2); return uint16_t(a[0]|(a[1]<<8));}
    uint32_t i(){auto a=take(4);uint32_t r;std::memcpy(&r,a.data(),4);return r;}
    uint64_t q(){auto a=take(8);uint64_t r;std::memcpy(&r,a.data(),8);return r;}
    void end(){need(pos==v.size(),"unexpected trailing bytes");}
};
struct TiffBuffer {
    Bytes data;
    void b(uint8_t v){data.push_back(v);}
    void h(uint16_t v){b(uint8_t(v));b(uint8_t(v>>8));}
    void i(uint32_t v){h(uint16_t(v));h(uint16_t(v>>16));}
    void q(uint64_t v){i(uint32_t(v));i(uint32_t(v>>32));}
    void put(View v){data.insert(data.end(),v.begin(),v.end());}
};
inline Bytes read_at(std::ifstream &f,uint64_t off,size_t size) {
    f.seekg(off); Bytes b(size); if(size) f.read(reinterpret_cast<char*>(b.data()),size);
    need(bool(f),"file read failed");return b;
}
inline Bytes read_file(const Path& p) {
    std::ifstream f(p,std::ios::binary);need(bool(f),"cannot open input");
    return read_at(f,0,size_t(std::filesystem::file_size(p)));
}

#include "legacy_frame.hpp"
#include "table_pack.hpp"
template<class F> void parallel(size_t count,unsigned threads,F work) {
    threads=unsigned(std::min<size_t>(threads,count));
    if(threads<=1){for(size_t i=0;i<count;i++)work(i);return;}
    std::atomic_size_t next=0;std::mutex m;std::exception_ptr error;
    auto loop=[&]{try{while(true){auto i=next.fetch_add(1);if(i>=count)break;work(i);}}
        catch(...){std::lock_guard<std::mutex> lock(m);if(!error)error=std::current_exception();next.store(count);}};
    {
        struct JoinGuard {
            std::vector<std::thread> threads;
            ~JoinGuard() noexcept {
                for (auto& t : threads) {
                    if (t.joinable()) t.join();
                }
            }
        } pool;
        pool.threads.reserve(threads-1);
        try {
            for(unsigned t=1;t<threads;t++) pool.threads.emplace_back(loop);
        } catch (...) {
            next.store(count);
            throw;
        }
        loop();
    }
    if(error)std::rethrow_exception(error);
}
inline double now_ms(){using namespace std::chrono;return duration<double,std::milli>(steady_clock::now().time_since_epoch()).count();}
inline size_t sample_count(uint32_t w,uint32_t h,uint32_t c) {
    need(w && h && c && c<=4 && uint64_t(w)*h <= (1ull<<30)/c,"unsupported image dimensions");
    return size_t(w)*h*c;
}
}

