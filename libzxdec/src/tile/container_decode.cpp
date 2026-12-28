// SPDX-License-Identifier: Apache-2.0
// Pure compile-time whitelist ZXIL v1/v2/v2.2 container decoder for libzxdec (Apache-2.0).
// Allows only tile modes 0..2, 8..11, 16, 32..36, and 45 (cross-page exact tile copy).

#include "read_workload.hpp"
#include "tile_whitelist.hpp"
#include "profile.hpp"
#include "read_pool.hpp"
#include "read_session.hpp"
#include "layout.hpp"
#include "zxi_capi.h"
#include "tile/edit_tree_decode.hpp"
#include "tile/v22_decode.hpp"
#include "tile/tile_integrity.hpp"
#include <cerrno>
#include <cstdio>
#include <optional>

using namespace zx;
namespace {

struct SourceReadError {
    const char* message;
};

void legacy(int status) {
    if (status == ZXI_IO_ERROR) throw SourceReadError{zxi_last_error()};
    if (status == ZXI_OUT_OF_MEMORY) throw std::bad_alloc();
    if (status != ZXI_OK) throw std::runtime_error(zxi_last_error());
}

struct Caller {
    char error_text[512]{};
    u64 parallel_batches{}, worker_tiles[4]{}, aux_threads{};
};

zx_host::ThreadSlot<Caller> callers;

struct TileInput {
    Bytes payload, ref_payload;
    Entry reference{};
    size_t reference_directory = 0;
};

// Keep adjacent worker state off the same cache line. Tail padding is intentional.
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4324)
#endif
struct alignas(64) ReadWorker {
    zxperf::Profile profile;
    u64 bytes = 0, tiles = 0, reference_reads = 0, reference_directory = 0;
    Handle event;
    TileInput input;
    TileScratch scratch;
    zx_v22::Decoder prediction;
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

struct ReadSession {
    ReadWorker workers[4]{};
    ReadPool pool;
};

template <class F> int api(F fn) noexcept {
    auto fail = [](zxil_result result, const char* message) {
        set_tile_error(message);
        return result;
    };
    try {
        fn();
        return ZXIL_SUCCESS;
    } catch (const SourceReadError& e) {
        return fail(ZXIL_READ_ERROR, e.message);
    } catch (const std::bad_alloc& e) {
        return fail(ZXIL_OUT_OF_MEMORY, e.what());
    } catch (const UnsupportedModeError& e) {
        return fail(ZXIL_UNSUPPORTED_MODE, e.what());
    } catch (const std::exception& e) {
        return fail(ZXIL_INVALID_DATA, e.what());
    } catch (...) {
        return fail(ZXIL_INVALID_DATA, "Unknown native error");
    }
}

// Validate one-hop cross-page same-coordinate reference for mode 45 stack reuse.
void validate_stack_ref(const Indices& layers, u32 layer_count, u32 layer, u32 level,
                        u32 tx, u32 ty, u32 index, u32 channels) {
    need(layer < layer_count && !level, "Invalid stack reference layer or level");
    const auto begin = layers.begin(), end = begin + layer_count;
    const auto upper = std::upper_bound(begin, end, index, [](u32 tile, const auto& page) {
        return tile < page.levels.front().base;
    });
    need(upper != begin, "Invalid stack reference index");
    const auto& ref = upper[-1];
    const auto& a = layers[layer].a;
    const auto& b = ref.a;
    const auto& grid = ref.levels.front();
    need(&ref != &layers[layer] && a.channels == channels && b.channels == channels &&
         a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height && a.sample == b.sample &&
         tx < grid.nx && ty < grid.ny && index == grid.base + u64(ty) * grid.nx + tx,
         "Invalid one-hop stack tile reference");
}

} // namespace

namespace zx {
void set_tile_error(const char* message) noexcept {
    if (auto* caller = callers.try_get())
        std::snprintf(caller->error_text, sizeof(caller->error_text), "%s", message);
}
} // namespace zx

struct zxil_reader {
    Handle file;
    zxi_layers_reader* v1 = nullptr;
    zxil_document d{};
    Bytes icc, edit_tree;
    bool v22 = false, has_checksum = false;
    zx_image_metadata display_metadata{};
    u32 base_layer = 0;
    Indices layers;
    u64 dir = 0, data = 0;
    std::vector<Entry> row;
    void* context{};
    int (*callback)(void*, u64, void*, size_t){};
    Handle owner_event;
    std::unique_ptr<ReadSession> session;
    ~zxil_reader() { if (v1) zxi_layers_close(v1); }

    void read(u64 offset, void* out, size_t n, Handle* own = nullptr) {
        if (!n) return;
        need(offset <= d.file_bytes && n <= d.file_bytes - offset && n <= UINT32_MAX, "File range out of bounds");
        if (callback) {
            if (callback(context, offset, out, n)) throw SourceReadError{"ZXIL callback read failed"};
            return;
        }
#ifdef _WIN32
        auto& event = own ? *own : owner_event;
        if (event.h == INVALID_HANDLE_VALUE) event.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event.h) {
            event.h = INVALID_HANDLE_VALUE;
            throw SourceReadError{"Cannot allocate read event"};
        }
        OVERLAPPED ov{};
        ov.hEvent = event.h;
        ov.Offset = DWORD(offset);
        ov.OffsetHigh = DWORD(offset >> 32);
        DWORD got = 0;
        BOOL ok = ReadFile(file.h, out, DWORD(n), &got, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(file.h, &ov, &got, TRUE);
        if (!ok || got != n) throw SourceReadError{"Short file read"};
#else
        (void)own;
        auto* dst = static_cast<Byte*>(out);
        size_t done = 0;
        while (done < n) {
            const ssize_t got = ::pread(file.fd, dst + done, n - done, off_t(offset + done));
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) throw SourceReadError{"Short file read"};
            done += size_t(got);
        }
#endif
    }

    Index& get(u32 i) {
        if (i == ZXIL_PREVIEW) i = d.layer_count;
        need(i < layers.size(), "Layer is absent");
        return layers[i];
    }
};

namespace {

void open_v1(zxil_reader& r, const char* p) {
    legacy(zxi_layers_open_file(p, &r.v1));
    zxi_layers_info doc{};
    legacy(zxi_layers_get_info(r.v1, &doc));
    zxi_bytes_view icc{};
    legacy(zxi_layers_get_icc(r.v1, &icc));
    r.d.version = 1;
    r.d.width = doc.width;
    r.d.height = doc.height;
    r.d.layer_count = doc.layer_count;
    r.d.has_preview = doc.has_preview;
    if (icc.size) r.icc.assign(static_cast<const Byte*>(icc.data), static_cast<const Byte*>(icc.data) + icc.size);
    for (u32 i = 0; i < doc.layer_count + doc.has_preview; ++i) {
        zxi_layer_info a{};
        legacy(zxi_layers_get_layer(r.v1, i == doc.layer_count ? ZXI_PREVIEW_INDEX : i, &a));
        Index idx;
        idx.name = a.name ? a.name : "";
        idx.a = {int32_t(a.bounds.x), int32_t(a.bounds.y), a.bounds.width, a.bounds.height, a.channels,
                 u32(a.depth == 8 ? ZXIL_U8 : ZXIL_U16), a.opacity, a.blend, a.visible, 1, nullptr,
                 int32_t(a.stored_bounds.x), int32_t(a.stored_bounds.y), a.stored_bounds.width, a.stored_bounds.height};
        idx.levels.push_back({a.bounds.width, a.bounds.height, 0, 0, 0});
        r.layers.push_back(std::move(idx));
    }
}

void open_v2(zxil_reader& r, const Header& h) {
    r.v22 = h.minor == 2 && (h.flags & 1) && !(h.flags & ~(7u | zx_display_metadata::tile_flag)) && h.reserved < h.layers;
    need(h.major == 2 && h.head == 64 &&
         (r.v22 || (!h.minor && !(h.flags & ~zx_display_metadata::tile_flag) && !h.reserved)),
         "Unsupported ZXIL revision or features");
    r.base_layer = h.reserved;
    r.has_checksum = (h.flags & tile_integrity::flag) != 0;
    need(h.w && h.h && h.layers && h.layers <= 65535 && h.preview <= 1 &&
         (h.tile == 256 || h.tile == 512 || h.tile == 1024) &&
         h.names <= 64 * 1024 * 1024 && h.icc <= 64 * 1024 * 1024, "Invalid ZXIL header");
    need(h.file_bytes == r.d.file_bytes, "Declared file length differs from input");
    r.d = {2, h.w, h.h, h.layers, h.preview, h.tile, h.file_bytes, 0};
    r.dir = index_start(h);
    need(r.dir <= h.file_bytes && h.tiles <= (h.file_bytes - r.dir) / sizeof(Entry), "Truncated tile index");
    r.data = r.dir + h.tiles * sizeof(Entry);
    std::vector<LayerDisk> disk(h.layers + h.preview);
    std::string names(h.names, '\0');
    r.icc.resize(h.icc);
    const u64 at = tile_integrity::read_metadata(r, h, disk, names, r.icc, r.display_metadata);
    if (r.display_metadata.flags & ZX_IMAGE_WINDOW)
        need(std::all_of(disk.begin(), disk.end(), [](const LayerDisk& a) {
            return a.ch == 1 && a.type == ZXIL_U16;
        }), "ZXIL display window requires U16 grayscale pages");
    if (r.v22) {
        const zx_edit::View all_names(reinterpret_cast<const Byte*>(names.data()), names.size());
        const auto parts = (h.flags & 2) ? zx_edit::split(all_names) : zx_edit::Parts{all_names, {}};
        zx_edit::validate_regions(zx_edit::record_bytes(disk), parts.names, parts.tree, h.layers);
        if (h.flags & 2) {
            need(h.preview && disk.back().w == h.w && disk.back().h == h.h &&
                 disk.back().x == 0 && disk.back().y == 0 && disk.back().opacity == 65535 &&
                 disk.back().blend == 0 && disk.back().visible == 1, "Editing tree requires a full composite");
            r.edit_tree.assign(parts.tree.begin(), parts.tree.end());
            names.resize(parts.names.size());
        } else if (h.preview) {
            const auto& preview = disk.back();
            need(preview.w <= h.w && preview.h <= h.h && preview.opacity == 65535 &&
                 preview.blend == 0 && preview.visible == 1, "Invalid ZXIL v2.2 preview record");
        }
    }
    u64 base = 0;
    for (size_t i = 0; i < disk.size(); ++i) {
        auto& a = disk[i];
        need(!a.reserved && a.tile_base == base && a.name_offset <= names.size() &&
             a.name_size <= names.size() - a.name_offset, "Invalid layer directory");
        Page p;
        p.a = {a.x, a.y, a.w, a.h, a.ch, a.type, a.opacity, a.blend, a.visible, a.levels, nullptr, a.x, a.y, a.w, a.h};
        p.name = names.substr(a.name_offset, a.name_size);
        validate_page(p, i == h.layers);
        Index idx;
        idx.a = p.a;
        idx.name = std::move(p.name);
        base = add_levels(idx, base, h.tile, a.levels);
        r.layers.push_back(std::move(idx));
    }
    need(base == h.tiles, "Tile count mismatch");
    r.d.open_read_bytes = at;
}

} // namespace

extern "C" {

void zxil_profile_workers(uint64_t* out) {
    if (!out) return;
    const auto* state = zxperf::profiles.peek();
    if (state) std::memcpy(out, state->workers, sizeof(state->workers));
    else std::memset(out, 0, sizeof(state->workers));
}

void zxil_profile(int enable, uint64_t* out) {
    auto* state = enable ? zxperf::profiles.try_get() : zxperf::profiles.peek();
    if (!state) {
        if (out) std::fill_n(out, zxperf::Stages, uint64_t{});
        return;
    }
    if (out) std::memcpy(out, state->local.n, sizeof(state->local.n));
    state->local = {};
    state->current = enable ? &state->local : nullptr;
}

const char* zxil_error() {
    const auto* caller = callers.peek();
    return caller ? caller->error_text : "ZXIL error storage unavailable";
}

int zxil_open(const char* p, zxil_reader** out) {
    if (out) *out = nullptr;
    return api([&] {
        need(out, "Missing reader output");
        auto r = std::make_unique<zxil_reader>();
        auto src = path(p);
#ifdef _WIN32
        r->file.h = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_FLAG_RANDOM_ACCESS | FILE_FLAG_OVERLAPPED, nullptr);
        LARGE_INTEGER n{};
        if (r->file.h == INVALID_HANDLE_VALUE || !GetFileSizeEx(r->file.h, &n) || n.QuadPart < 0)
            throw SourceReadError{"Cannot open input"};
        r->d.file_bytes = n.QuadPart;
#else
        r->file.fd = ::open(src.c_str(), O_RDONLY);
        struct stat st{};
        if (r->file.fd < 0 || ::fstat(r->file.fd, &st) != 0 || st.st_size < 0)
            throw SourceReadError{"Cannot open input"};
        r->d.file_bytes = u64(st.st_size);
#endif
        Header h{};
        r->read(0, &h, sizeof h);
        need(!std::memcmp(h.magic, "ZXIL", 4), "Not a ZXIL file");
        if (h.major == 1) open_v1(*r, p);
        else open_v2(*r, h);
        *out = r.release();
    });
}

int zxil_open_source(u64 length, void* context, int (*read)(void*, u64, void*, size_t), zxil_reader** out) {
    if (out) *out = nullptr;
    return api([&] {
        need(read && out, "Missing reader callback");
        auto r = std::make_unique<zxil_reader>();
        r->d.file_bytes = length;
        r->context = context;
        r->callback = read;
        Header h{};
        r->read(0, &h, sizeof h);
        need(!std::memcmp(h.magic, "ZXIL", 4), "Not a ZXIL file");
        open_v2(*r, h);
        *out = r.release();
    });
}

void zxil_job_counts(u64* out, int reset) {
    auto* caller = callers.peek();
    if (out) {
        if (!caller) { std::fill_n(out, 5, u64{}); return; }
        out[0] = caller->parallel_batches;
        std::copy_n(caller->worker_tiles, 4, out + 1);
    }
    if (reset && caller) {
        caller->parallel_batches = 0;
        std::fill_n(caller->worker_tiles, 4, u64{});
    }
}

uint64_t zxil_aux_thread_count(int reset) {
    auto* caller = callers.peek();
    if (!caller) return 0;
    const auto count = caller->aux_threads;
    if (reset) caller->aux_threads = 0;
    return count;
}

int zxil_begin_read_session(zxil_reader* r) {
    return api([&] {
        need(r && !r->v1 && !r->callback && !r->session, "Invalid ZXIL read session");
        r->session = std::make_unique<ReadSession>();
    });
}

int zxil_read_rows(zxil_reader* r, unsigned threads, size_t count,
                   void (*item)(void*, unsigned, size_t), void* context) {
    return api([&] {
        need(r && r->session && threads >= 2 && threads <= 4 && count >= threads && item,
             "Invalid ZXIL row batch");
        auto* caller = callers.try_get();
        r->session->pool.run(threads, count, [&](unsigned id, size_t index) { item(context, id, index); },
                             caller ? &caller->aux_threads : nullptr);
    });
}

void zxil_close(zxil_reader* r) { delete r; }

int zxil_info(zxil_reader* r, zxil_document* out) {
    return api([&] { need(r && out, "Missing document"); *out = r->d; });
}

int zxil_get_layer(zxil_reader* r, u32 i, zxil_layer* out) {
    return api([&] {
        need(r && out, "Missing layer output");
        auto& item = r->get(i);
        *out = item.a;
        out->name = item.name.c_str();
    });
}

int zxil_get_display_metadata(zxil_reader* r, zx_image_metadata* metadata) {
    return api([&] { need(r && metadata, "Missing display metadata output"); *metadata = r->display_metadata; });
}

int zxil_get_icc(zxil_reader* r, const void** data, size_t* n) {
    return api([&] { need(r && data && n, "Missing ICC output"); *data = r->icc.data(); *n = r->icc.size(); });
}

int zxil_get_edit_tree(zxil_reader* r, const void** data, size_t* n) {
    return api([&] { need(r && data && n, "Missing edit tree output"); *data = r->edit_tree.data(); *n = r->edit_tree.size(); });
}

int zxil_level_size(zxil_reader* r, u32 i, u32 l, u32* w, u32* h) {
    return api([&] {
        need(r && w && h, "Missing size output");
        auto& a = r->get(i);
        need(l < a.levels.size(), "Level is absent");
        *w = a.levels[l].w;
        *h = a.levels[l].h;
    });
}

static int crop_job(zxil_reader* r, u32 i, u32 l, u32 x, u32 y, u32 w, u32 h,
                    void* dst, size_t bytes, size_t stride, zxil_io* io, u32 threads,
                    int (*cancel)(void*), void* context, bool desktop) {
    if (io) *io = {};
    return api([&] {
        need(r && dst && w && h && threads >= 1 && threads <= (desktop ? 64u : 4u), "Invalid viewport");
        auto& a = r->get(i);
        need(l < a.levels.size(), "Level is absent");
        auto lev = a.levels[l];
        const u32 ch = a.a.channels, typ = a.a.sample, bpp = ch * (typ == 1 ? 1u : 2u);
        const auto row_bytes = size_t(w) * bpp;
        if (!stride) stride = row_bytes;
        need(x < lev.w && y < lev.h && w <= lev.w - x && h <= lev.h - y && stride >= row_bytes &&
             bytes >= row_bytes && (h == 1 || stride <= (bytes - row_bytes) / (h - 1)),
             "Rectangle or destination exceeds bounds");
        if (r->v1) {
            zxi_options opt{0, threads, 0};
            zxi_rect rect{x, y, w, h};
            zxi_read_stats s{};
            legacy(zxi_layers_read_into(r->v1, i == r->d.layer_count ? ZXI_PREVIEW_INDEX : i, &rect, &opt,
                                        dst, bytes, stride, &s));
            if (io) *io = {s.metadata_bytes, s.payload_bytes, s.stripes_read};
            return;
        }
        auto check_cancel = [&] {
            need(!cancel || !cancel(context), "Tile operation cancelled");
        };
        check_cancel();
        zxil_io stats{};
        const u32 t = r->d.tile_size, first = x / t, last = (x + w - 1) / t;
        const u32 top_tile = y / t, cols = last - first + 1, rows = (y + h - 1) / t - top_tile + 1;
        const size_t count = size_t(cols) * rows;
        const u64 base = lev.base + u64(top_tile) * lev.nx + first;
        const u64 span = u64(rows - 1) * lev.nx + cols;
        const bool merge = span <= UINT32_MAX / sizeof(Entry) &&
                           (span == count || (span <= 16384 && span <= 8 * count));
        const size_t pitch = merge ? lev.nx : cols;
        r->row.resize(merge ? size_t(span) : count);
        zxperf::Timer directory;
        if (merge) {
            stats.directory_bytes = tile_integrity::read_entries(*r, base, r->row.data(), size_t(span));
        } else {
            for (u32 j = 0; j < rows; ++j)
                stats.directory_bytes += tile_integrity::read_entries(*r, base + u64(j) * lev.nx, r->row.data() + j * pitch, cols);
        }
        directory.next(zxperf::Directory);
        std::optional<ReadSession> local;
        auto& session = r->session ? *r->session : local.emplace();
        // All valid entries have non-empty payloads. Count the intersecting
        // grid cells, not the optional gaps in a merged directory read.
        const auto covered = zxdec_internal::covered_extent(first, last, t, lev.w) *
                             zxdec_internal::covered_extent(top_tile, top_tile + rows - 1, t, lev.h);
        u64 packet_bytes = UINT64_MAX;
        if (threads > 1 && count > 1 &&
            covered <= zxdec_internal::compact_decode_bytes / bpp) {
            packet_bytes = 0;
            for (size_t j = 0; j < count && packet_bytes <= zxdec_internal::compact_packet_bytes; ++j) {
                const auto& e = r->row[(j / cols) * pitch + j % cols];
                // Copy packets point to another payload of unknown size.
                if (e.mode == 45u) { packet_bytes = UINT64_MAX; break; }
                packet_bytes += e.size;
            }
        }
        threads = zxdec_internal::read_workers(threads, count, covered, bpp, packet_bytes);
        std::unique_ptr<ReadWorker[]> extra;
        if (threads > std::size(session.workers)) extra = std::make_unique<ReadWorker[]>(threads);
        auto* workers = extra ? extra.get() : session.workers;
        for (unsigned id = 0; id < threads; ++id) {
            workers[id].profile = {};
            workers[id].bytes = workers[id].tiles = workers[id].reference_reads = workers[id].reference_directory = 0;
        }
        auto* caller = callers.try_get();
        auto* profile = zxperf::profiles.peek();
        const bool profiling = profile && profile->current;

        auto read_packet = [&](u64 index, const Entry& e, u32 tw, u32 th, u32 channels, Bytes& data, Handle* event) {
            require_whitelisted_mode(e.mode);
            const auto raw = raster_size(tw, th, channels, typ);
            const u32 trailer = r->has_checksum ? 4u : 0u;
            need(e.size >= trailer, "Missing ZXIL tile checksum");
            const u32 len = e.size - trailer;
            const bool fits = (e.mode == 45u) ? (len == 4u) : (len && len <= raw);
            need(fits && e.offset >= r->data && e.offset <= r->d.file_bytes && e.size <= r->d.file_bytes - e.offset,
                 "Invalid tile extent");
            if (zx_v22::new_mode(e.mode))
                need(r->v22 && (typ == ZXIL_U8 || typ == ZXIL_U16), "Invalid integer tile revision or type");
            data.resize(e.size);
            r->read(e.offset, data.data(), e.size, event);
            if (r->has_checksum) {
                tile_integrity::verify_packet(index, e.mode, data);
                data.resize(len);
            }
        };

        const auto& base_page = r->layers[r->base_layer];
        auto site = [](const Index& page) {
            const auto& pa = page.a;
            return zx_v22::Page{pa.x, pa.y, pa.width, pa.height, pa.channels, pa.sample, page.levels.front().base};
        };
        const auto stack_reference = [&](u32 mode) {
            return mode == 45u && (ch == 1u || (i < r->d.layer_count && ch == 3u && typ == ZXIL_U8));
        };
        auto load = [&](TileInput& in, const Entry& e, u32 left, u32 top, u32 tw, u32 th, Handle* event) {
            const u64 index = lev.base + u64(top / t) * lev.nx + left / t;
            read_packet(index, e, tw, th, ch, in.payload, event);
            if (e.mode != 45u) return;
            const u32 ref_index = zx_v22::read32(in.payload);
            u32 rc = ch;
            if (stack_reference(e.mode)) {
                validate_stack_ref(r->layers, r->d.layer_count, i, l, left / t, top / t, ref_index, ch);
            } else {
                zx_v22::Reference ref{};
                need((i == ZXIL_PREVIEW || i == r->d.layer_count) && !l && a.a.width == r->d.width &&
                     a.a.height == r->d.height && zx_v22::reference_site(site(base_page), site(a), t, left, top, tw, th, ref) &&
                     ref_index == ref.index, "Invalid reference tile location");
                rc = base_page.a.channels;
            }
            in.reference_directory = tile_integrity::read_entries(*r, ref_index, &in.reference, 1,
                [&](u64 at, void* out_buf, size_t size) { r->read(at, out_buf, size, event); });
            need(!zx_v22::dependent(in.reference.mode), "Reference tile has a dependency");
            read_packet(ref_index, in.reference, tw, th, rc, in.ref_payload, event);
        };

        size_t batch_start = 0;
        std::array<TileInput, 8> prefetched;
        const size_t fetch_count = desktop && threads > 4 ? threads : r->v22 ? 4u : prefetched.size();
        std::vector<TileInput> extra_input(r->callback && fetch_count > prefetched.size() ? fetch_count : 0u);
        auto* input = extra_input.empty() ? prefetched.data() : extra_input.data();

        auto task = [&](unsigned id, size_t index) {
            auto& worker = workers[id];
            zxperf::WorkerScope scope(profiling, worker.profile);
            const auto started = scope.state ? zxperf::now() : 0;
            const auto row = index / cols, col = index % cols;
            const Entry e = r->row[row * pitch + col];
            const u32 left = (first + u32(col)) * t, top = (top_tile + u32(row)) * t;
            const u32 tw = std::min(t, lev.w - left), th = std::min(t, lev.h - top);
            auto& in = r->callback ? input[index - batch_start] : worker.input;
            if (!r->callback) {
                zxperf::Timer reading;
                load(in, e, left, top, tw, th, &worker.event);
                reading.next(zxperf::Payload);
            }
            worker.bytes += e.size;
            ++worker.tiles;
            const u32 x0 = std::max(x, left), x1 = std::min(x + w, left + tw);
            const u32 y0 = std::max(y, top), y1 = std::min(y + h, top + th);
            Byte* dest = static_cast<Byte*>(dst) + size_t(y0 - y) * stride + size_t(x0 - x) * bpp;
            const Window win{x0 - left, y0 - top, x1 - left, y1 - top, dest, stride};

            if (stack_reference(e.mode)) {
                ++worker.reference_reads;
                worker.reference_directory += in.reference_directory;
                worker.bytes += in.reference.size;
                if (zx_v22::new_mode(in.reference.mode))
                    zx_v22::decode_window(in.reference.mode, in.ref_payload, tw, th, ch, typ, {}, 0, win, worker.prediction);
                else
                    decode_window(in.reference.mode, in.ref_payload, tw, th, ch, typ, win, worker.scratch);
            } else if (zx_v22::new_mode(e.mode) && !zx_v22::dependent(e.mode)) {
                // Validate the entire packet but reconstruct only the rows
                // and columns needed by this predictor and destination.
                zx_v22::decode_window(e.mode, in.payload, tw, th, ch, typ, {}, 0, win, worker.prediction);
            } else if (zx_v22::new_mode(e.mode)) {
                Bytes ref;
                u32 ref_channels = 0;
                if (e.mode == 45u) {
                    ref_channels = base_page.a.channels;
                    ref.resize(raster_size(tw, th, ref_channels, typ));
                    if (zx_v22::new_mode(in.reference.mode)) {
                        zx_v22::decode(in.reference.mode, in.ref_payload, tw, th, ref_channels, typ, {}, 0, ref);
                    } else {
                        decode_window(in.reference.mode, in.ref_payload, tw, th, ref_channels, typ,
                                      {0, 0, tw, th, ref.data(), ref.size() / th}, worker.scratch);
                    }
                    ++worker.reference_reads;
                    worker.reference_directory += in.reference_directory;
                    worker.bytes += in.reference.size;
                }
                Bytes pixels(raster_size(tw, th, ch, typ));
                zx_v22::decode(e.mode, in.payload, tw, th, ch, typ, ref, ref_channels, pixels);
                for (u32 row_y = y0; row_y < y1; ++row_y) {
                    const auto pos = (size_t(row_y - top) * tw + x0 - left) * bpp;
                    std::memcpy(dest + size_t(row_y - y0) * stride, pixels.data() + pos, size_t(x1 - x0) * bpp);
                }
            } else {
                decode_window(e.mode, in.payload, tw, th, ch, typ, win, worker.scratch);
            }

            if (scope.state) {
                auto elapsed = zxperf::now() - started;
                auto& n = worker.profile.n;
                n[zxperf::Task] += elapsed;
                n[zxperf::Longest] = std::max(n[zxperf::Longest], elapsed);
                n[zxperf::Scratch] = std::max<uint64_t>(
                    n[zxperf::Scratch],
                    in.payload.capacity() + in.ref_payload.capacity() + worker.scratch.tile.capacity() + scope.state->kernel_bytes);
            }
        };

        auto run = [&](size_t start, size_t n) {
            const u32 active = u32(std::min<size_t>(threads, n));
            if (active == 1) {
                for (size_t j = 0; j < n; ++j) task(0, start + j);
            } else {
                if (caller) ++caller->parallel_batches;
                session.pool.run(active, n, [&](unsigned id, size_t j) { task(id, start + j); }, caller ? &caller->aux_threads : nullptr);
            }
        };

        if (r->callback) {
            for (; batch_start < count;) {
                const auto n = std::min(fetch_count, count - batch_start);
                for (size_t j = 0; j < n; ++j) {
                    const size_t index = batch_start + j, row = index / cols, col = index % cols;
                    const u32 left = (first + u32(col)) * t, top = (top_tile + u32(row)) * t;
                    load(input[j], r->row[row * pitch + col], left, top,
                         std::min(t, lev.w - left), std::min(t, lev.h - top), nullptr);
                }
                run(batch_start, n);
                batch_start += n;
                check_cancel();
            }
        } else if (cancel) {
            const auto batch = std::max<size_t>(16, threads);
            for (size_t pos = 0; pos < count; pos += batch) {
                run(pos, std::min(batch, count - pos));
                check_cancel();
            }
        } else {
            run(0, count);
        }

        stats.tile_count = u32(std::min<size_t>(count, UINT32_MAX));
        for (unsigned id = 0; id < threads; ++id) {
            stats.payload_bytes += workers[id].bytes;
            stats.directory_bytes += workers[id].reference_directory;
            // The public statistics counter is 32-bit. Saturate instead of wrapping.
            stats.tile_count += static_cast<uint32_t>(std::min<u64>(
                workers[id].reference_reads, UINT32_MAX - stats.tile_count));
            if (caller && id < std::size(session.workers)) caller->worker_tiles[id] += workers[id].tiles;
            if (profiling) {
                if (id < std::size(session.workers)) profile->workers[id] = workers[id].profile;
                profile->current->merge(workers[id].profile);
            }
        }
        if (io) *io = stats;
    });
}

int zxil_crop_job(zxil_reader* r, u32 i, u32 l, u32 x, u32 y, u32 w, u32 h, void* dst, size_t bytes,
                  zxil_io* io, u32 threads, int (*cancel)(void*), void* context) {
    return crop_job(r, i, l, x, y, w, h, dst, bytes, 0, io, threads, cancel, context, false);
}

int zxil_crop_desktop(zxil_reader* r, u32 i, u32 l, u32 x, u32 y, u32 w, u32 h, void* dst, size_t bytes, size_t stride,
                      u32 threads, int (*cancel)(void*), void* context) {
    return crop_job(r, i, l, x, y, w, h, dst, bytes, stride, nullptr, threads, cancel, context, true);
}

int zxil_crop_threads(zxil_reader* r, u32 i, u32 l, u32 x, u32 y, u32 w, u32 h, void* dst, size_t bytes,
                      zxil_io* io, u32 threads) {
    return zxil_crop_job(r, i, l, x, y, w, h, dst, bytes, io, threads, nullptr, nullptr);
}

int zxil_crop(zxil_reader* r, u32 i, u32 l, u32 x, u32 y, u32 w, u32 h, void* dst, size_t bytes, zxil_io* io) {
    return zxil_crop_threads(r, i, l, x, y, w, h, dst, bytes, io, 1);
}

} // extern "C"
