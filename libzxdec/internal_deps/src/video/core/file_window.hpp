// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "clip_decode.hpp"
#include <memory>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace zxv1::clip {

// Keep one file identity through validation and processing. A worker owns a
// view only while touching the frame. Offsets are file-relative, even on x86.
class FileMapping {
#ifdef _WIN32
    struct Close { void operator()(void* handle) const { CloseHandle(handle); } };
    using Handle = std::unique_ptr<void, Close>;
    Handle file_, mapping_;
#else
    int fd_ = -1;
#endif
    uint64_t size_;
    size_t granularity_;
public:
#ifdef _WIN32
    enum class Mode { read, create, extend };
    FileMapping(const fs::path& path, uint64_t bytes, Mode mode = Mode::read) : size_(bytes) {
        const bool writing = mode != Mode::read;
        require(bytes && bytes <= max_offset, "invalid file mapping size");
        const HANDLE file = CreateFileW(path.c_str(), writing ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ,
            writing ? 0 : FILE_SHARE_READ, nullptr, mode == Mode::create ? CREATE_NEW : OPEN_EXISTING,
            writing ? FILE_ATTRIBUTE_NORMAL : FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        require(file != INVALID_HANDLE_VALUE, "cannot open mapped file");
        file_.reset(file);
        LARGE_INTEGER length;
        require(GetFileSizeEx(file, &length) && length.QuadPart >= 0 &&
                (writing ? uint64_t(length.QuadPart) <= bytes : uint64_t(length.QuadPart) == bytes),
                "file size does not match metadata");
        mapping_.reset(CreateFileMappingW(file, nullptr, writing ? PAGE_READWRITE : PAGE_READONLY,
                                          DWORD(bytes >> 32), DWORD(bytes), nullptr));
        require(bool(mapping_), "cannot create file mapping");
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        granularity_ = info.dwAllocationGranularity;
    }
#else
    FileMapping(const fs::path& path, uint64_t bytes) : size_(bytes) {
        const auto page = sysconf(_SC_PAGESIZE);
        require(page > 0, "invalid page size");
        granularity_ = size_t(page);
        fd_ = ::open(path.c_str(), O_RDONLY);
        require(fd_ >= 0, "cannot open raw input");
        struct stat st;
        if (fstat(fd_, &st) != 0 || st.st_size < 0 || uint64_t(st.st_size) != bytes) {
            ::close(fd_);
            throw std::runtime_error("raw file size does not match metadata");
        }
#ifdef POSIX_FADV_SEQUENTIAL
        if (bytes >= 256u * 1024u) (void)posix_fadvise(fd_, 0, 0, POSIX_FADV_SEQUENTIAL);
#endif
    }
    ~FileMapping() { if (fd_ >= 0) ::close(fd_); }
protected:
    void release_descriptor() { ::close(fd_); fd_ = -1; }
public:
#endif
    FileMapping(const FileMapping&) = delete;
    FileMapping& operator=(const FileMapping&) = delete;

    template<class T> class Window {
        void* base_;
        size_t skip_, mapped_;
    public:
        Window(const FileMapping& file, uint64_t offset, uint64_t bytes) {
            skip_ = size_t(offset % file.granularity_);
            require(bytes && offset <= file.size_ && bytes <= file.size_ - offset &&
                    bytes <= SIZE_MAX - skip_, "invalid mapped range");
            mapped_ = skip_ + size_t(bytes);
            const auto start = offset - skip_;
#ifdef _WIN32
            base_ = MapViewOfFile(file.mapping_.get(), std::is_const_v<T> ? FILE_MAP_READ : FILE_MAP_WRITE,
                                  DWORD(start >> 32), DWORD(start), mapped_);
            require(base_ != nullptr, "cannot map file window");
#else
            static_assert(std::is_const_v<T>);
            base_ = mmap(nullptr, mapped_, PROT_READ, MAP_PRIVATE, file.fd_, off_t(start));
            require(base_ != MAP_FAILED, "cannot map file window");
#ifdef MADV_SEQUENTIAL
            if (mapped_ >= 256u * 1024u) (void)madvise(base_, mapped_, MADV_SEQUENTIAL);
#endif
#endif
        }
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;
        ~Window() {
#ifdef _WIN32
            UnmapViewOfFile(base_);
#else
            munmap(base_, mapped_);
#endif
        }
        std::span<T> bytes() const { return {static_cast<T*>(base_) + skip_, mapped_ - skip_}; }
    };
    using Read = Window<const uint8_t>;
#ifdef _WIN32
    using Write = Window<uint8_t>;
#endif
};

} // namespace zxv1::clip
