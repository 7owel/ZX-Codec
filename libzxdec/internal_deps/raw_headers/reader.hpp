// SPDX-License-Identifier: Apache-2.0
// This product includes DNG technology under license by Adobe.
#pragma once
// Pure compile-time whitelist RAW archive reader for libzxdec (Apache-2.0).
// Full sensor reads preflight every strip. Rectangular reads check only
// intersecting strips. Legacy modes 0/9/12 are excluded in both paths.

#include "public_profile.hpp"
#include "zxdec_internal.hpp"
#include "archive.hpp"
#include <functional>
#include <new>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace rw {

#ifdef _WIN32
class Mapping {
    HANDLE file = INVALID_HANDLE_VALUE, mapping = nullptr;
    void close() {
        if (data.data()) UnmapViewOfFile(data.data());
        if (mapping) CloseHandle(mapping);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
public:
    View data;
    Mapping() = default;
    explicit Mapping(const Path& path) {
        file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        try {
            need(file != INVALID_HANDLE_VALUE, "cannot open archive");
            LARGE_INTEGER size{};
            need(GetFileSizeEx(file, &size) && size.QuadPart >= HEADER, "short archive");
            mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
            need(mapping != nullptr, "cannot map archive");
            auto p = static_cast<const Byte*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
            need(p != nullptr, "cannot view archive");
            data = {p, size_t(size.QuadPart)};
        } catch (...) {
            close();
            throw;
        }
    }
    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;
    ~Mapping() { close(); }
};
#else
class Mapping {
    int fd = -1;
    void close() {
        if (data.data()) ::munmap(const_cast<Byte*>(data.data()), data.size());
        data = {};
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
public:
    View data;
    Mapping() = default;
    explicit Mapping(const Path& path) {
        fd = ::open(path.c_str(), O_RDONLY);
        try {
            need(fd >= 0, "cannot open archive");
            struct stat st{};
            need(::fstat(fd, &st) == 0 && st.st_size >= int64_t(HEADER), "short archive");
            void* p = ::mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
            need(p != MAP_FAILED, "cannot map archive");
            data = {static_cast<const Byte*>(p), size_t(st.st_size)};
        } catch (...) {
            close();
            throw;
        }
    }
    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;
    ~Mapping() { close(); }
};
#endif

struct Archive {
    Mapping file;
    View all;
    Header h;
    Maps maps;
    Profile color;
    std::vector<uint64_t> starts;
    uint64_t metaAt, indexBytes;
    uint64_t length{};
    using ReadAt = std::function<void(uint64_t, std::span<Byte>)>;
    ReadAt read_at;

    explicit Archive(uint64_t size, ReadAt read) : length(size), read_at(std::move(read)) { parse(); }
    explicit Archive(const Path& p) : file(p), all(file.data), length(all.size()) { parse(); }
    explicit Archive(View bytes) : all(bytes), length(bytes.size()) { parse(); }

    View range(uint64_t at, size_t n, Bytes& owned) const {
        bounds(at, n, length);
        if (!read_at) return all.subspan(size_t(at), n);
        owned.resize(n);
        if (n) read_at(at, owned);
        return owned;
    }

    void parse() {
        Bytes head, index;
        h = Header::parse(range(0, HEADER, head));
        indexBytes = HEADER + h.mapSize + 4ull * h.count;
        bounds(0, indexBytes, length);
        metaAt = indexBytes;
        uint64_t at = indexBytes;
        if (h.version == 3) {
            bounds(at, h.payload, length);
            metaAt = at + h.payload;
            h.metaSize = h.metaRaw = length - metaAt;
        } else {
            bounds(at, h.metaSize, length);
            at += h.metaSize;
            need(h.payload == length - at, "incorrect archive length");
        }
        auto tables = range(HEADER, indexBytes - HEADER, index);
        auto map = tables.first(h.mapSize);
        if (h.version == 2) {
            need(map.size() >= 80, "missing ZXRW2 descriptor");
            color = Profile::parse(map.last(80));
            map = map.first(map.size() - 80);
        }
        maps = readmaps(map);
        Cursor c{tables.subspan(h.mapSize)};
        for (unsigned i = 0; i < h.count; i++) {
            starts.push_back(at);
            auto size = c.i();
            need(size != 0, "empty strip");
            bounds(at, size, length);
            at += size;
        }
        starts.push_back(at);
        need(at == (h.version == 3 ? metaAt : length), "invalid strip extent");
    }

    Bytes metadata(unsigned = 1) const {
        Bytes bytes;
        auto m = range(metaAt, h.metaSize, bytes);
        if (h.version == 3) {
            need(!m.empty(), "sensor-only stream has no DNG metadata");
            return export_template(m);
        }
        need(h.flags != 2, "Unsupported legacy pre-release container.");
        if (h.flags == 1) return expand(m, h.metaRaw);
        need(m.size() == h.metaRaw, "wrong legacy metadata length");
        return Bytes(m.begin(), m.end());
    }

    Profile profile(unsigned threads) const {
        if (h.version == 2) return color;
        if (h.version == 1 && h.flags == 2) return Profile(LutSource::legacy_unavailable);
        try {
            return companion_profile(threads);
        } catch (const zxdec_internal::StatusError&) {
            throw;
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const InvalidTable&) {
            return Profile(LutSource::invalid_table);
        } catch (const std::exception&) {
            return Profile(LutSource::damaged_metadata);
        }
    }

    Profile companion_profile(unsigned threads) const {
        if (h.version == 3) {
            if (!h.metaSize) return {};
            Bytes scratch;
            const auto fixed = range(metaAt, size_t(std::min<uint64_t>(8, h.metaSize)), scratch);
            if (indexed_meta(fixed)) {
                Bytes tables;
                const auto header = range(metaAt + 4, 8, tables);
                Cursor c{header};
                const auto original = c.i(), holes = c.i();
                need(holes && holes <= 262144u, "Invalid DNG hole count");
                const auto index = uint64_t(holes) * 8;
                bounds(12, index, h.metaSize);
                const auto dir = range(metaAt + 12, size_t(index), tables);
                Cursor d{dir};
                std::vector<std::pair<uint32_t, uint32_t>> ranges;
                uint64_t removed = 0, previous = 0;
                for (uint32_t i = 0; i < holes; ++i) {
                    const auto pos = d.i(), n = d.i();
                    bounds(pos, n, original);
                    need(n && pos >= previous, "Invalid DNG hole order");
                    previous = uint64_t(pos) + n;
                    removed += n;
                    ranges.emplace_back(pos, n);
                }
                const uint64_t data = metaAt + 12 + index;
                need(uint64_t(original) - removed == length - data, "Invalid DNG companion extent");
                const auto fetch = [&](uint64_t at, std::span<Byte> dest) {
                    uint64_t skipped = 0;
                    for (const auto& [off, n] : ranges) {
                        if (at >= uint64_t(off) + n) skipped += n;
                        else {
                            need(at + dest.size() <= off, "DNG tag overlaps sensor payload");
                            break;
                        }
                    }
                    Bytes tmp;
                    const auto bytes = range(data + at - skipped, dest.size(), tmp);
                    std::copy(bytes.begin(), bytes.end(), dest.begin());
                };
                return profile_from_dng(Dng(original, fetch));
            }
            const uint64_t root = first_ifd(fixed);
            auto attempt = [&](uint64_t gap) {
                const auto fetch = [&](uint64_t at, std::span<Byte> dest) {
                    need(!gap || at + dest.size() <= 8 || at >= 8 + gap, "DNG tag overlaps sensor payload");
                    const auto from = at >= 8 + gap ? at - gap : at;
                    Bytes tmp;
                    const auto bytes = range(metaAt + from, dest.size(), tmp);
                    std::copy(bytes.begin(), bytes.end(), dest.begin());
                };
                return profile_from_dng(Dng(h.metaSize + gap, fetch));
            };
            need(root >= 8 && root + h.metaSize - 8 <= UINT32_MAX, "Unsupported trailing DNG directory");
            if (root + 2 <= h.metaSize) return attempt(0);
            return attempt(root - 8);
        }
        auto sk = skeleton(metadata(threads));
        Dng dng(sk.bytes);
        return profile_from_dng(dng);
    }

    // Unconditionally verify every strip uses a whitelisted mode before decoding.
    void preflight() const {
        for (size_t i = 0; i < h.count; ++i) {
            const auto at = starts[i];
            bounds(at, 1, length);
            Byte mode{};
            if (read_at) read_at(at, {&mode, 1});
            else mode = all[size_t(at)];
            check_strip_mode(h, mode);
        }
    }

    Words unpack_strip(size_t i) const {
        Bytes packed;
        View v = range(starts[i], starts[i + 1] - starts[i], packed);
        return unpacket(h, i, v);
    }

    void strip(size_t i, uint16_t* dst) const {
        const auto s = band(h, i);
        const auto ranked = unpack_strip(i);
        for (unsigned y = 0; y < s.h; y++) {
            size_t at = size_t(y) * s.w * s.ch;
            restore_row(s, maps, 0, y, s.w, ranked.data() + at, dst + at);
        }
    }

    void decode(uint16_t* dst, unsigned threads) const {
        preflight();
        parallel(h.count, threads, [&](size_t i) { strip(i, dst + i * h.strip * h.shape.w * h.shape.ch); });
    }

    Words pixels(unsigned threads) const {
        Words out(sample_count(h.shape.w, h.shape.h, h.shape.ch));
        decode(out.data(), threads);
        return out;
    }
};

} // namespace rw
