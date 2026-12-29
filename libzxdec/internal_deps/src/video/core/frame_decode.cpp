// SPDX-License-Identifier: Apache-2.0
#include "../../common/once.hpp"
#include "../../common/rans_decode.hpp"
// Keep included visual-codec scratch local in both SDK and DLL builds.
#define ZXV1_FRAME_SCRATCH
#include "../../common/bit_ops.hpp"
#include "frame_decode.hpp"
#if defined(ZX_VIDEO_RUNTIME_DISPATCH) && !defined(ZXV1_NATIVE_AVX2)
#include "../../../include/zx_simd_runtime.h"
#include "frame_decode_avx2.hpp"
#define ZX_VIDEO_SELECT_AVX2
#endif
#include "decode_scratch.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include "simd.hpp"
#include "joining_thread.hpp"
#include <zstd.h>

namespace zxv1 {
namespace {

#include "frame_common.hpp"

inline zx_vec256 unfold_words(zx_vec256 z) {
    const auto sign = simde_mm256_sub_epi16(simde_mm256_setzero_si256(), simde_mm256_and_si256(z,simde_mm256_set1_epi16(1)));
    return simde_mm256_xor_si256(simde_mm256_srli_epi16(z,1), sign);
}

template<int depth> void restore_words(zx_vec256 d, Byte* cur, const Byte* above,
                                      const Byte* green, const Byte* green_above, size_t off) {
    auto v = simde_mm256_add_epi16(d, above_or_zero(above,off));
    if (green) v = simde_mm256_add_epi16(v, simde_mm256_sub_epi16(load(green+off), above_or_zero(green_above,off)));
    if constexpr (depth < 16) v = simde_mm256_and_si256(v, simde_mm256_set1_epi16((1 << depth)-1));
    store(cur+off, v);
}

template<int depth> void decode_words(zx_vec256 z, Byte* cur, const Byte* above,
                                      const Byte* green, const Byte* green_above, size_t off) {
    restore_words<depth>(unfold_words(z), cur, above, green, green_above, off);
}

template<int depth> void decode_row(Byte* cur, const Byte* above, const Byte* green,
                                   const Byte* green_above, const Byte* packed, size_t pitch, size_t width) {
    constexpr size_t step = depth == 8 ? 1 : 2;
    constexpr unsigned mask = (1u << depth) - 1;
    size_t x = 0;
    for (; x + 32 <= width; x += 32) {
        if constexpr (depth == 8) {
            const auto sign = movm_epi8_avx2(get32(packed+x/8));
            const auto magnitude = unpack_bytes<7>(packed+pitch+x/8,pitch);
            const auto d = simde_mm256_xor_si256(magnitude,sign);
            auto v = simde_mm256_add_epi8(d, above_or_zero(above,x));
            if (green) v = simde_mm256_add_epi8(v, simde_mm256_sub_epi8(load(green+x), above_or_zero(green_above,x)));
            store(cur+x,v);
        } else {
            const auto low = unpack_bytes<8>(packed + x/8, pitch);
            const auto high = unpack_bytes<depth-8>(packed + 8*pitch + x/8,pitch);
            zx_vec256 a, b;
            widen(low, high, a, b);
            decode_words<depth>(a, cur,above,green,green_above,2*x);
            decode_words<depth>(b, cur,above,green,green_above,2*x+32);
        }
    }
    if (x == width) return;
    std::array<uint32_t, depth> masks{};
    ZXV1_SCALAR_LOOP
    for (int b = 0; b < depth; ++b) {
        std::memcpy(&masks[b], packed+b*pitch+x/8, (width-x+7)/8);
        if (masks[b] >> (width-x)) fail("ZXV1 nonzero row padding");
    }
    ZXV1_SCALAR_LOOP
    for (unsigned j = 0; x+j < width; ++j) {
        const size_t off = (x+j)*step;
        unsigned z = 0;
        ZXV1_SCALAR_LOOP
        for (int b=0; b<depth; ++b) z |= ((masks[b] >> j) & 1u) << b;
        unsigned v = (z >> 1) ^ (0u-(z & 1));
        if (above) v += sample<depth>(above+off);
        if (green) v += sample<depth>(green+off);
        if (green_above) v -= sample<depth>(green_above+off);
        put_sample<depth>(cur+off,v & mask);
    }
}

// Vertical predictors carry state down a column. Aligned column strips preserve
// that dependency and the original last-word padding check.
template<int depth> void unpack_vertical_columns(const Layout& l,const Byte* source,Byte* destination,
                                                 const Byte* green,size_t x,size_t end,
                                                 size_t first_row=0,size_t stop_row=SIZE_MAX) {
    constexpr size_t bytes=depth==8 ? 1 : 2;
    const size_t off=x*bytes;
    for(size_t first=first_row;first<std::min(l.height,stop_row);first+=l.stripe_rows) {
        const size_t rows=std::min(l.height-first,l.stripe_rows),pitch=rows*l.packed_row;
        for(size_t r=0;r<rows;++r) {
            const size_t y=first+r;
            Byte* row=destination+y*l.stride+off;
            const Byte* g=green ? green+y*l.stride+off : nullptr;
            const Byte* packed=source+first*l.packed_row*depth+r*l.packed_row+x/8;
            decode_row<depth>(row,y ? row-l.stride : nullptr,g,g && y ? g-l.stride : nullptr,
                              packed,pitch,end-x);
        }
    }
}

// Reconstruct complete stripes while their entropy output is cache-hot. Zstd
// retains contiguous history. Older frames outside streaming decoder limits
// can still go through the original single-shot path.
template<int depth>
bool decode_vertical_stream(const Layout& l, ZSTD_DCtx* ctx, std::span<const Byte> compressed,
                            Byte* residual, Byte* dst, const Byte* green) {
    checked_zstd(ZSTD_DCtx_reset(ctx, ZSTD_reset_session_only));
    ZSTD_inBuffer input{compressed.data(), compressed.size(), 0};
    ZSTD_outBuffer output{residual, 0, 0};
    size_t remaining = 1;
    const size_t group_rows = l.stripe_rows;
    for (size_t row = 0; row < l.height; row += group_rows) {
        const size_t end = std::min(l.height, row + group_rows);
        output.size = end * l.packed_row * depth;
        while (output.pos < output.size) {
            const auto previous = output.pos, consumed = input.pos;
            remaining = ZSTD_decompressStream(ctx, &output, &input);
            if (ZSTD_isError(remaining) || (!remaining && output.pos != l.packed_size) ||
                (output.pos == previous && input.pos == consumed)) return false;
        }
        unpack_vertical_columns<depth>(l, residual, dst, green, 0, l.width, row, end);
    }
    return remaining == 0 && input.pos == input.size;
}


template<int depth> void decode_vertical(const Layout& l, const Byte* source, Byte* destination,
                                         const Byte* green) {
    for (size_t first = 0; first < l.height; first += l.stripe_rows) {
        const size_t rows = std::min(l.height - first, l.stripe_rows);
        const size_t pitch = rows * l.packed_row;
        for (size_t r = 0; r < rows; ++r) {
            const size_t y = first + r;
            const size_t pixel_off = y * l.stride, packed_off = first * l.packed_row * depth + r * l.packed_row;
            const Byte* g = green ? green + pixel_off : nullptr;
            const Byte* gu = g && y ? g - l.stride : nullptr;
            Byte* cur = destination + pixel_off;
            decode_row<depth>(cur, y ? cur - l.stride : nullptr, g, gu, source + packed_off, pitch, l.width);
        }
    }
}
void decode_vertical_plane(unsigned bits, const Layout& l, const Byte* source,
                           Byte* destination, const Byte* green) {
    switch (bits) {
    case 8: return decode_vertical<8>(l, source, destination, green);
    case 10: return decode_vertical<10>(l, source, destination, green);
    case 12: return decode_vertical<12>(l, source, destination, green);
    default: return decode_vertical<16>(l, source, destination, green);
    }
}

template<int depth> void unpack_byte_rows(const Layout& layout, const Byte* data,
                                          size_t packed_size, Byte* output, const Byte* green,
                                          size_t first=0,size_t last=SIZE_MAX) {
    const auto mask_bytes = byte_row_mask_size(layout);
    const auto width = layout.width;
    last = std::min(last,width);
    const Byte* low = data + mask_bytes;
    const Byte* high = low + layout.raw_size / 2;
    const Byte* end = data + packed_size;
    const auto forbidden = simde_mm256_set1_epi8(static_cast<char>(0xffu << (depth - 8)));
    if (layout.height % 8 && data[mask_bytes - 1] >> (layout.height % 8))
        fail("ZXV1 nonzero alpha row mask padding");
    for (size_t y = 0; y < layout.height; ++y) {
        const bool has_high = ((data[y/8] >> (y % 8)) & 1u) != 0;
        if (has_high && size_t(end - high) < width) fail("ZXV1 truncated alpha row");
        Byte* row = output + y * layout.stride;
        const Byte* above = y ? row - layout.stride : nullptr;
        const Byte* g = green ? green + y * layout.stride : nullptr;
        const Byte* g_above = g && y ? g - layout.stride : nullptr;
        size_t x = first;
        if (has_high) {
            for (; x + 32 <= last; x += 32) {
                const auto upper = load(high + x);
                if (!simde_mm256_testz_si256(upper, forbidden)) fail("ZXV1 invalid alpha residual width");
                zx_vec256 a, b;
                widen(load(low + x), upper, a, b);
                decode_words<depth>(a, row, above, g, g_above, 2*x);
                decode_words<depth>(b, row, above, g, g_above, 2*x + 32);
            }
        } else {
            for (; x + 32 <= last; x += 32) {
                const auto folded = load(low + x);
                const auto sign = simde_mm256_cmpeq_epi8(simde_mm256_and_si256(folded, simde_mm256_set1_epi8(1)),
                                                    simde_mm256_set1_epi8(1));
                const auto delta = simde_mm256_xor_si256(
                    simde_mm256_and_si256(simde_mm256_srli_epi16(folded, 1), simde_mm256_set1_epi8(0x7f)), sign);
                const auto a = simde_mm256_cvtepi8_epi16(simde_mm256_castsi256_si128(delta));
                const auto b = simde_mm256_cvtepi8_epi16(simde_mm256_extracti128_si256(delta, 1));
                restore_words<depth>(a, row, above, g, g_above, 2*x);
                restore_words<depth>(b, row, above, g, g_above, 2*x + 32);
            }
        }
        for (; x < last; ++x) {
            constexpr unsigned mask = (1u << depth) - 1;
            const unsigned z = unsigned(low[x]) | (has_high ? unsigned(high[x]) << 8 : 0u);
            if (z > mask) fail("ZXV1 invalid alpha residual width");
            const auto off = 2*x;
            unsigned v = (z >> 1) ^ (0u - (z & 1u));
            if (above) v += sample<depth>(above + off);
            if (g) v += sample<depth>(g + off);
            if (g_above) v -= sample<depth>(g_above + off);
            put_sample<depth>(row + off, v & mask);
        }
        if (has_high) high += width;
        low += width;
    }
    if (high != end) fail("ZXV1 trailing alpha row bytes");
}


void unpack_translated_rows(const Layout& l, unsigned bits, const Byte* desc, Byte* dst, unsigned workers) {
    const unsigned mask = (1u << bits) - 1;
    const auto vector_mask = simde_mm256_set1_epi16(static_cast<short>(mask));
    unsigned acc = 0;
    for (size_t x = 0; x < l.width; ++x) {
        const unsigned delta = sample<16>(desc + 2*x);
        if (delta > mask) fail("ZXV1 invalid row template");
        acc = (acc+delta)&mask;
        put_sample<16>(dst+2*x, acc);
    }
    // The template stays in L1. Other rows have no dependency on their
    // predecessors; wide aligned rows can bypass write-allocate traffic.
    const bool stream = l.raw_size >= (1u << 20) && l.stride % 64 == 0 &&
                        reinterpret_cast<uintptr_t>(dst) % 64 == 0;
    std::vector<uint16_t> row_offsets;
    if (workers>1) {
        row_offsets.resize(l.height);
        for (size_t y=1;y<l.height;++y) {
            const auto delta=sample<16>(desc+2*(l.width+y-1));
            if (delta>mask) fail("ZXV1 invalid row offset");
            row_offsets[y]=uint16_t((row_offsets[y-1]+delta)&mask);
        }
    }
    decode_ranges(l.height-1,workers,[&](size_t first,size_t last) {
        unsigned offset = first ? row_offsets[first] : 0;
        for (size_t y = first+1; y <= last; ++y) {
            const unsigned delta = sample<16>(desc+2*(l.width+y-1));
            if (delta > mask) fail("ZXV1 invalid row offset");
            offset = (offset+delta)&mask;
            const auto add = simde_mm256_set1_epi16(static_cast<short>(offset));
            Byte* row = dst + y*l.stride;
            size_t x = 0;
            for (; x+16 <= l.width; x+=16) {
                const auto words = simde_mm256_and_si256(simde_mm256_add_epi16(load(dst+2*x), add), vector_mask);
                if (stream) simde_mm256_stream_si256(reinterpret_cast<zx_vec256*>(row+2*x), words);
                else store(row+2*x, words);
            }
            for (; x < l.width; ++x) put_sample<16>(row+2*x, (sample<16>(dst+2*x)+offset)&mask);
        }
        if (stream) simde_mm_sfence();
    });
}




#include "b10_decode.hpp"
#include "vl2_decode.hpp"

} // namespace

static void decode_into_impl(std::span<const Byte> payload, const std::vector<Plane>& planes, unsigned bits,
                             std::span<Byte> raw, unsigned plane_workers, DecodeStats* stats,
                             bool stream_output, FrameDecodeScratch* owned,
                             ReaderDecodeScratch* reader_scratch = nullptr) {
    if (payload.size() >= 4 && !std::memcmp(payload.data(), "ZVL2", 4))
        return vl2::decode(payload, planes, bits, raw, plane_workers, stats, stream_output, owned);
    if (payload.size() >= 4 && !std::memcmp(payload.data(), "ZVL1", 4)) {
        unsupported("ZVL1 video layout is not enabled in public libzxdec");
    }
    if (payload.size() >= 7 && !std::memcmp(payload.data(), "ZIF3", 4) && payload[6] == 0)
        fail("unsupported legacy ZIF3 HLG frame layout");
    using Clock = std::chrono::steady_clock;
    const auto now = [&] { return stats ? Clock::now() : Clock::time_point{}; };
    const auto elapsed = [](auto start, auto end) {
        return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count());
    };
    const auto start = now();
    size_t total;
    const auto layout = plane_layouts(planes,bits,total);
    if (raw.size() != total) fail("ZXV1 output buffer has the wrong size");
    size_t pos = fixed_header + directory_entry*planes.size();
    const bool graphics = payload.size() >= pos && payload[3] == '3' && payload[6] == 1;
    if (payload.size() < pos || std::memcmp(payload.data(),"ZIF",3) ||
        (!graphics && payload[3] != '1' && payload[3] != '2') ||
        payload[4] != planes.size() || payload[5] != bits || (!graphics && payload[6]) || payload[7])
        fail("ZXV1 invalid frame header");
    const auto maximum_method = graphics ? translated_rows : payload[3] == '2' ? green_byte_rows : green_vertical;
    struct Channel {
        size_t offset{}, size{}, destination{}, residual{};
        Method method{};
    };
    std::array<Channel, 4> channels{};
    size_t destination = 0;
    for (size_t i = 0; i < planes.size(); ++i) {
        const auto m_scan = Method(payload[fixed_header + i * directory_entry]);
        if (graphics && m_scan == Method(8))
            unsupported("ZXV1 ZIF3 mode 8 matte layout is not enabled in public libzxdec");
    }
    for (size_t i = 0; i < planes.size(); ++i) {
        const Byte* e = payload.data()+fixed_header+i*directory_entry;
        const auto method = Method(e[0]);
        if (is_gradient(method))
            fail("unsupported legacy ZIF2 gradient plane layout");
        const size_t n = get32(e+1);
        const bool b10_plane = method == med_rans10 && payload[3] == '1' && bits == 10 &&
                               planes.size() == 3 && !planes[i].green_difference && b10::eligible(layout[i]);
        if (!n || n > payload.size()-pos || (method > maximum_method && !b10_plane) ||
            (uses_green(method) && !can_difference(planes,i)) ||
            (method >= byte_rows && bits == 8))
            fail("ZXV1 invalid plane directory");
        Channel info{pos, n, destination, 0, method};
        if (method == stored) {
            if (n != layout[i].raw_size) fail("ZXV1 invalid stored plane size");
        } else if (b10_plane) {
            if (n >= layout[i].raw_size) fail("ZXV1 B10 oversized plane");
        } else {
            const auto [min_size, max_size] = packed_bounds(layout[i], method);
            const auto residual_size = ZSTD_getFrameContentSize(payload.data() + pos, n);
            if (residual_size < min_size || residual_size > max_size ||
                checked_zstd(ZSTD_findFrameCompressedSize(payload.data() + pos, n)) != n)
                fail("ZXV1 invalid compressed plane size");
            info.residual = size_t(residual_size);
        }
        channels[i] = info;
        pos += n;
        destination += layout[i].raw_size;
    }
    if (pos != payload.size()) fail("ZXV1 trailing frame bytes");
    if (stats) stats->setup_ns += elapsed(start, now());

    struct GreenChannel {
        std::mutex mutex;
        std::condition_variable changed;
        bool done=false;
        std::exception_ptr error;
        void wait() {
            std::unique_lock lock(mutex);
            changed.wait(lock,[this]{return done;});
            if(error)std::rethrow_exception(error);
        }
        void finish(std::exception_ptr problem={}) {
            { std::lock_guard lock(mutex); error=problem; done=true; }
            changed.notify_all();
        }
    };
    const auto run_channel = [&](size_t i, DecodeStats& stage, GreenChannel* green_ready) {
        const auto c = channels[i];
        // For 4:2:0 B10 the Y plane owns four times as many samples as U or V.
        // Give Y the extra two lanes at 8T, keeping the same total thread cap.
        const bool b10_420 = plane_workers == 8 && planes.size() == 3 &&
            channels[0].method == med_rans10 && channels[1].method == med_rans10 &&
            channels[2].method == med_rans10 && layout[0].width == 2 * layout[1].width &&
            layout[0].height == 2 * layout[1].height && layout[2].width == layout[1].width &&
            layout[2].height == layout[1].height;
        const auto budget=b10_420 ? (i == 0 ? 5u : i == 1 ? 2u : 1u)
                                  : plane_budget(plane_workers,i,planes.size());
        auto* stripes = reader_scratch ? &reader_scratch->stripe_pools[i] : nullptr;
        const auto& l = layout[i];
        const auto* src = payload.data() + c.offset;
        auto* dst = raw.data() + c.destination;
        auto mark = now();
        if (c.method == med_rans10) {
            b10::decode(l,{src,c.size},dst,budget,stripes);
        } else if (c.method == stored) {
            decode_ranges(l.height,budget,[&](size_t first,size_t last) {
                const size_t at=first*l.stride,n=(last-first)*l.stride;
                check_stored(src+at,n,bits);
                std::memcpy(dst+at,src+at,n);
            }, stripes);
        } else {
            FrameDecodeScratch local;
            auto& scratch = reader_scratch ? reader_scratch->planes[plane_workers == 1 ? 0 : i]
                                         : owned ? *owned : local;
            auto* residual = scratch.residual.reserve(c.residual);
            if (owned && planes.size()==3 && planes[1].green_difference &&
                (bits==10 || bits==16) && l.raw_size >= 4*1024*1024 &&
                (c.method==vertical || c.method==green_vertical)) {
                const auto unpack = bits == 10 ? decode_vertical_stream<10> : decode_vertical_stream<16>;
                if (unpack(l, scratch.decompressor(), {src,c.size}, residual, dst,
                           uses_green(c.method) ? raw.data() : nullptr)) return;
            }
            const size_t got = checked_zstd(ZSTD_decompressDCtx(scratch.decompressor(), residual, c.residual, src, c.size));
            if (got != c.residual) fail("ZXV1 plane decoded size mismatch");
            if (stats) stage.entropy_ns += elapsed(mark, now());
            const bool from_green = uses_green(c.method);
            if (from_green && green_ready) green_ready->wait();
            mark = now();
            const auto* green = from_green ? raw.data() : nullptr;
            switch (c.method) {
            case translated_rows: unpack_translated_rows(l, bits, residual, dst, budget); break;
            case byte_rows:
            case green_byte_rows:
                decode_ranges((l.width+31)/32,budget,[&](size_t first,size_t last) {
                    if (bits == 10) unpack_byte_rows<10>(l,residual,c.residual,dst,green,32*first,32*last);
                    else if (bits == 12) unpack_byte_rows<12>(l,residual,c.residual,dst,green,32*first,32*last);
                    else unpack_byte_rows<16>(l,residual,c.residual,dst,green,32*first,32*last);
                }, stripes);
                break;
            default:
                if (budget==1) decode_vertical_plane(bits,l,residual,dst,green);
                else decode_ranges((l.width+31)/32,budget,[&](size_t first,size_t last) {
                    const size_t x=32*first,end=std::min(l.width,32*last);
                    switch (bits) {
                    case 8: unpack_vertical_columns<8>(l,residual,dst,green,x,end); break;
                    case 10: unpack_vertical_columns<10>(l,residual,dst,green,x,end); break;
                    case 12: unpack_vertical_columns<12>(l,residual,dst,green,x,end); break;
                    default: unpack_vertical_columns<16>(l,residual,dst,green,x,end);
                    }
                }, stripes);
                break;
            }
        }
        if (stats) stage.transform_ns += elapsed(mark, now());
    };
    const auto workers = std::min<size_t>(plane_workers, planes.size());
    DecodeStats sequential;
    if (workers <= 1) {
        for (size_t i = 0; i < planes.size(); ++i) run_channel(i, sequential, nullptr);
        if (stats) {
            stats->entropy_ns += sequential.entropy_ns;
            stats->transform_ns += sequential.transform_ns;
        }
        return;
    }

    // Entropy decoding is independent. Only reconstructing R/B may await G.
    std::array<DecodeStats, 4> stages{};
    std::array<std::exception_ptr, 4> errors{};
    GreenChannel green;
    std::atomic<size_t> next{0};
    const auto worker = [&] {
        for (;;) {
            const auto i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= planes.size()) return;
            try {
                run_channel(i, stages[i], &green);
                if (!i) green.finish();
            } catch (...) {
                errors[i] = std::current_exception();
                if (!i) green.finish(errors[i]);
            }
        }
    };
    if (reader_scratch) {
        reader_scratch->plane_pool.run(unsigned(workers),workers,[&](unsigned,size_t){worker();});
    } else {
        std::vector<zxv1::JoiningThread> pool;
        pool.reserve(workers-1);
        for (size_t i = 1; i < workers; ++i) pool.emplace_back(worker);
        worker();
    }
    for (size_t i = 0; i < planes.size(); ++i) {
        if (errors[i]) std::rethrow_exception(errors[i]);
        if (stats) {
            stats->entropy_ns += stages[i].entropy_ns;
            stats->transform_ns += stages[i].transform_ns;
        }
    }
}

#ifdef ZX_VIDEO_SELECT_AVX2
// Keep all other packet types and layouts on the portable backend.
static bool dispatch_avx2(std::span<const Byte> payload, const std::vector<Plane>& planes, unsigned bits) {
    return bits == 16 && (planes.size() == 3 || planes.size() == 4) &&
           payload.size() >= fixed_header + directory_entry * planes.size() &&
           !std::memcmp(payload.data(), "ZIF1", 4) && payload[4] == planes.size() &&
           payload[5] == bits && !payload[6] && !payload[7] && zx_simd_avx2();
}
#endif

void decode_into(std::span<const Byte> payload, const std::vector<Plane>& planes, unsigned bits,
                 std::span<Byte> raw, unsigned plane_workers, DecodeStats* stats, bool stream_output,
                 ReaderDecodeScratch* reader_scratch) {
#ifdef ZX_VIDEO_SELECT_AVX2
    if (dispatch_avx2(payload, planes, bits)) return zxv1_avx2::decode_into(payload, planes, bits, raw, plane_workers, stats, stream_output, reader_scratch);
#endif
    decode_into_impl(payload, planes, bits, raw, plane_workers, stats, stream_output, nullptr, reader_scratch);
}

void decode_into_worker(std::span<const Byte> payload, const std::vector<Plane>& planes,
                        unsigned bits, std::span<Byte> raw, FrameDecodeScratch& scratch) {
#ifdef ZX_VIDEO_SELECT_AVX2
    if (dispatch_avx2(payload, planes, bits)) return zxv1_avx2::decode_into_worker(payload, planes, bits, raw, scratch);
#endif
    // Some malformed payloads can throw after a streaming store and before the
    // transform's ordinary exit fence. Order them before notifying the caller.
    struct Fence { ~Fence() { simde_mm_sfence(); } } fence;
    decode_into_impl(payload, planes, bits, raw, 1, nullptr, true, &scratch);
}

void decode_frame(std::span<const Byte> payload, const std::vector<Plane>& planes, unsigned bits,
                  Bytes& raw, DecodeStats* stats) {
    size_t total;
    layouts(planes, bits, total);
    raw.resize(total);
    zxv1::decode_into(payload, planes, bits, raw, 1, stats);
}
} // namespace zxv1
