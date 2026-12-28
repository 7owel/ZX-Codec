// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include "zxil_v2.h"
#include "zxi_capi.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <new>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
// This executable performs only single-threaded reads.
bool fail_next = false, fail_slots = false;
unsigned refused = 0;
}

void* operator new(std::size_t n) {
    if (fail_next) {
        fail_next = false;
        throw std::bad_alloc();
    }
    if (auto* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (fail_slots) { ++refused; return nullptr; }
    try { return ::operator new(n); } catch (...) { return nullptr; }
}
void operator delete(void* p, const std::nothrow_t&) noexcept { ::operator delete(p); }

int main() {
    std::ifstream file("tile-fault-input.zxil", std::ios::binary);
    std::vector<char> bytes(std::istreambuf_iterator<char>(file), {});
    CHECK(bytes.size() > 64);
    zxdec_reader* reader = nullptr;
    CHECK(zxdec_open_memory(bytes.data(), bytes.size(), &reader) == ZXDEC_OK);
    const zxdec_rect rect{0,0,1,1};
    unsigned char pixel[8]{};
    auto read = [&] { return zxdec_read_layer(reader,0,0,&rect,pixel,sizeof(pixel),0,1); };

    // Fail the initial directory allocation and the diagnostic allocation in its handler.
    fail_slots = fail_next = true;
    CHECK(read() == ZXDEC_ERR_OUT_OF_MEMORY && !fail_next && refused);
    CHECK(std::strstr(zxil_error(), "unavailable"));
    CHECK(std::strstr(zxdec_last_error(), "unavailable"));
    const unsigned before = refused;
    uint64_t counters[9]{1};
    zxil_profile(1,counters);
    CHECK(refused > before && !counters[0]);
    CHECK(read() == ZXDEC_OK);
    zxil_profile(0,counters);
    CHECK(std::all_of(std::begin(counters),std::end(counters),[](auto n){ return !n; }));
    zxdec_close(reader);
    CHECK(zxdec_open_memory(bytes.data(),64,&reader) == ZXDEC_ERR_CORRUPT && !reader);
    CHECK(zxi_open_memory(nullptr,0,nullptr) == ZXI_INVALID_ARGUMENT);
    CHECK(std::strstr(zxi_last_error(), "unavailable"));
    zxil_reader* internal = nullptr;
    CHECK(zxil_open("tile-fault-input.zxil/missing",&internal) == ZXIL_READ_ERROR && !internal);
    auto fail_header = [](void* src, uint64_t offset, void* out, size_t n) {
        if (offset || n > 16) return -1;
        std::memcpy(out, src, n);
        return 0;
    };
    CHECK(zxdec_open_callbacks(bytes.size(),fail_header,bytes.data(),&reader) == ZXDEC_ERR_IO && !reader);
    fail_slots = false;
    // The same thread must recover both diagnostics and profiling.
    CHECK(zxdec_open_memory(bytes.data(),64,&reader) == ZXDEC_ERR_CORRUPT && !reader);
    CHECK(*zxdec_last_error() && !std::strstr(zxdec_last_error(), "unavailable"));
    CHECK(zxdec_open_memory(bytes.data(),bytes.size(),&reader) == ZXDEC_OK);
    zxil_profile(1,nullptr);
    CHECK(read() == ZXDEC_OK);
    zxil_profile(0,counters);
    CHECK(std::any_of(std::begin(counters),std::end(counters),[](auto n){ return n != 0; }));
    zxdec_close(reader);

    const char* path = "tile-fault-work.zxil";
    CHECK(std::ofstream(path,std::ios::binary).write(bytes.data(),std::streamsize(bytes.size())));
#ifdef _WIN32
    // The signature probe shares write access. The decoder's second open does not.
    HANDLE writer = CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(writer != INVALID_HANDLE_VALUE);
    CHECK(zxdec_open_file(path,&reader) == ZXDEC_ERR_IO && !reader);
    CHECK(CloseHandle(writer));
#endif
    CHECK(zxdec_open_file(path,&reader) == ZXDEC_OK);
#ifdef _WIN32
    HANDLE locker = CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(locker != INVALID_HANDLE_VALUE);
    OVERLAPPED pos{};
    CHECK(LockFileEx(locker,LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,0,MAXDWORD,0,&pos));
    CHECK(read() == ZXDEC_ERR_IO);
    CHECK(UnlockFileEx(locker,0,MAXDWORD,0,&pos));
    CHECK(CloseHandle(locker));
    CHECK(read() == ZXDEC_OK);
#else
    // Shrink after the header check. A real pread now returns EOF in a validated range.
    CHECK(std::ofstream(path,std::ios::binary).write(bytes.data(),64));
    CHECK(read() == ZXDEC_ERR_IO);
#endif
    zxdec_close(reader);
    CHECK(std::ofstream(path,std::ios::binary).write(bytes.data(),64));
    CHECK(zxdec_open_file(path,&reader) == ZXDEC_ERR_CORRUPT && !reader);
}
