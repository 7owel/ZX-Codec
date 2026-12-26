// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#endif

namespace zx_platform {
namespace fs = std::filesystem;

inline bool valid_utf8(std::string_view text) {
    for (size_t i = 0; i < text.size();) {
        const auto first = uint8_t(text[i++]);
        if (first == 0) return false;
        if (first < 0x80) continue;
        unsigned rest;
        uint32_t code;
        uint32_t minimum;
        if (first >= 0xc2 && first <= 0xdf) {
            rest = 1; code = first & 0x1f; minimum = 0x80;
        } else if (first >= 0xe0 && first <= 0xef) {
            rest = 2; code = first & 0x0f; minimum = 0x800;
        } else if (first >= 0xf0 && first <= 0xf4) {
            rest = 3; code = first & 7; minimum = 0x10000;
        } else return false;
        if (rest > text.size() - i) return false;
        while (rest--) {
            const auto byte = uint8_t(text[i++]);
            if ((byte & 0xc0) != 0x80) return false;
            code = (code << 6) | (byte & 0x3f);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            return false;
    }
    return true;
}

class ReadFile {
public:
    ReadFile() = default;
    ReadFile(const ReadFile&) = delete;
    ReadFile& operator=(const ReadFile&) = delete;
    ~ReadFile() {
#ifdef _WIN32
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
#else
        if (fd >= 0) close(fd);
#endif
    }
    bool open(const fs::path& path, bool share_delete = false, bool random_access = false,
              bool position_reads = false, bool sequential = false) {
#ifdef _WIN32
        overlapped = position_reads;
        const DWORD hint = random_access ? FILE_FLAG_RANDOM_ACCESS
                         : (sequential ? FILE_FLAG_SEQUENTIAL_SCAN : FILE_ATTRIBUTE_NORMAL);
        const DWORD flags = hint | (overlapped ? FILE_FLAG_OVERLAPPED : 0);
        handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | (share_delete ? FILE_SHARE_DELETE : 0),
                             nullptr, OPEN_EXISTING, flags, nullptr);
        return handle != INVALID_HANDLE_VALUE;
#else
        (void)share_delete;
        (void)position_reads;
        fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
#ifdef POSIX_FADV_SEQUENTIAL
        if (sequential && !random_access) (void)posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#else
        (void)random_access;
        (void)sequential;
#endif
        return true;
#endif
    }
    bool size(uint64_t& bytes) const {
#ifdef _WIN32
        LARGE_INTEGER length{};
        if (!GetFileSizeEx(handle, &length) || length.QuadPart < 0) return false;
        bytes = uint64_t(length.QuadPart);
#else
        struct stat length{};
        if (fstat(fd, &length) || !S_ISREG(length.st_mode) || length.st_size < 0) return false;
        bytes = uint64_t(length.st_size);
#endif
        return true;
    }
    bool read_at(uint64_t offset, void* output, size_t bytes
#ifdef _WIN32
                 , HANDLE reusable_event = nullptr
#endif
    ) const {
#ifdef _WIN32
        if (offset > uint64_t(INT64_MAX) || bytes > UINT32_MAX ||
            bytes > uint64_t(INT64_MAX) - offset) return false;
        if (!bytes) return true;
        if (overlapped) {
            HANDLE owned = nullptr;
            HANDLE ev = reusable_event;
            if (!ev) {
                owned = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                if (!owned) return false;
                ev = owned;
            }
            OVERLAPPED operation{};
            operation.hEvent = ev;
            operation.Offset = DWORD(offset);
            operation.OffsetHigh = DWORD(offset >> 32);
            DWORD actual{};
            BOOL ok = ::ReadFile(handle, output, DWORD(bytes), &actual, &operation);
            if (!ok && GetLastError() == ERROR_IO_PENDING)
                ok = GetOverlappedResult(handle, &operation, &actual, TRUE);
            if (owned) CloseHandle(owned);
            return ok && actual == bytes;
        }
        LARGE_INTEGER position{};
        position.QuadPart = LONGLONG(offset);
        DWORD actual{};
        return SetFilePointerEx(handle, position, nullptr, FILE_BEGIN) &&
               ::ReadFile(handle, output, DWORD(bytes), &actual, nullptr) && actual == bytes;
#else
        constexpr auto limit = uint64_t(std::numeric_limits<off_t>::max());
        if (offset > limit || bytes > limit - offset) return false;
        auto* dest = static_cast<uint8_t*>(output);
        while (bytes) {
            const auto result = pread(fd, dest, std::min(bytes, size_t(std::numeric_limits<ssize_t>::max())), off_t(offset));
            if (result < 0 && errno == EINTR) continue;
            if (result <= 0) return false;
            const auto read = size_t(result);
            offset += read;
            dest += read;
            bytes -= read;
        }
        return true;
#endif
    }
#ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE;
private:
    bool overlapped = false;
#else
    int fd = -1;
#endif
};

class Mapping {
public:
    Mapping() = default;
    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;
    ~Mapping() {
#ifdef _WIN32
        if (data.data()) UnmapViewOfFile(data.data());
        if (mapping) CloseHandle(mapping);
#else
        if (data.data()) munmap(const_cast<uint8_t*>(data.data()), data.size());
#endif
    }
    bool map(size_t size, bool sequential = false) {
#ifdef _WIN32
        (void)sequential;
        mapping = CreateFileMappingW(file.handle, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (!mapping) return false;
        const auto* view = static_cast<const uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, size));
        if (!view) return false;
#else
        const auto* view = static_cast<const uint8_t*>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, file.fd, 0));
        if (view == MAP_FAILED) return false;
#ifdef MADV_SEQUENTIAL
        if (sequential && size >= 256u * 1024u)
            (void)madvise(const_cast<uint8_t*>(view), size, MADV_SEQUENTIAL);
#else
        (void)sequential;
#endif
#endif
        data = {view, size};
        return true;
    }
    ReadFile file;
    std::span<const uint8_t> data;
private:
#ifdef _WIN32
    HANDLE mapping = nullptr;
#endif
};

inline fs::path temp_name(const fs::path& path) {
    static std::atomic<uint64_t> serial{0};
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = getpid();
#endif
    auto name = path;
    name += ".part-" + std::to_string(pid) + "-" + std::to_string(serial++);
    return name;
}

inline fs::path reserve_output(const fs::path& path, const char* error) {
    for (unsigned i = 0; i < 16; ++i) {
        auto tmp = temp_name(path);
#ifdef _WIN32
        auto file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
            return tmp;
        }
        if (GetLastError() != ERROR_FILE_EXISTS) break;
#else
        const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd >= 0) {
            close(fd);
            return tmp;
        }
        if (errno != EEXIST) break;
#endif
    }
    throw std::runtime_error(error);
}

inline bool publish(const fs::path& temporary, const fs::path& destination, bool replace) {
#ifdef _WIN32
    // A reader without FILE_SHARE_DELETE can briefly outlive its last read.
    // Only retry the atomic rename. Never unlink or change destination attributes.
    for (DWORD delay = 1;; delay *= 2) {
        if (MoveFileExW(temporary.c_str(), destination.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0))
            return true;
        const DWORD error = GetLastError();
        if (delay > 32 || (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION &&
                           error != ERROR_LOCK_VIOLATION)) {
            SetLastError(error);
            return false;
        }
        Sleep(delay);
    }
#else
    if (replace) return rename(temporary.c_str(), destination.c_str()) == 0;
    if (link(temporary.c_str(), destination.c_str())) return false;
    return unlink(temporary.c_str()) == 0;
#endif
}

inline void publish_or_throw(const fs::path& temporary, const fs::path& destination, bool replace,
                             const char* message) {
    if (publish(temporary, destination, replace)) return;
#ifdef _WIN32
    const DWORD error = GetLastError();
    throw std::runtime_error(std::string(message) + " (GetLastError=" + std::to_string(error) + ")");
#else
    const int error = errno;
    throw std::runtime_error(std::string(message) + " (errno=" + std::to_string(error) + ")");
#endif
}

inline bool publish_directory(const fs::path& temporary, const fs::path& destination) {
#ifdef _WIN32
    return MoveFileW(temporary.c_str(), destination.c_str()) != 0;
#elif defined(__APPLE__)
    return renamex_np(temporary.c_str(), destination.c_str(), RENAME_EXCL) == 0;
#else
    constexpr unsigned no_replace = 1;
    return syscall(SYS_renameat2, AT_FDCWD, temporary.c_str(), AT_FDCWD, destination.c_str(), no_replace) == 0;
#endif
}
}
