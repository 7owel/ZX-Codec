// SPDX-License-Identifier: Apache-2.0
#include "read_workload.hpp"
#include "common/image_metadata.hpp"
#include "internal.hpp"
#include "codec/w102_band.hpp"
#include "codec/zxi8.hpp"

namespace zxi {
namespace {
constexpr auto magic = zx16::magic;
constexpr std::array<Byte, 4> legacy_magic{'Z','X','T','I'};
constexpr std::array<Byte, 8> legacy_layout{8,1,1,0,0,0,0,0};

uint32_t count_for(uint32_t extent, uint32_t block) { return 1 + (extent - 1) / block; }

constexpr uint64_t zxi16_mode2_worker_working_bytes(
    uint32_t bw, uint32_t bh, uint32_t channels, uint32_t depth,
    bool file_or_cb, uint64_t max_part_bytes, bool needs_temp) noexcept {
    const auto sat_add = [](uint64_t a, uint64_t b) noexcept -> uint64_t {
        return b > UINT64_MAX - a ? UINT64_MAX : a + b;
    };
    const uint64_t stripe_bytes = uint64_t(bw) * bh * (uint64_t(channels) * (depth / 8u));
    const uint64_t input_peak = file_or_cb ? max_part_bytes : 0u;
    const uint64_t temp_peak = needs_temp ? stripe_bytes : 0u;
    // tag=2 holds residual storage (stripe_bytes) + ZSTD_DCtx (<= 1 MiB);
    // tag=0 copies directly into output (0 extra);
    // tag=1 releases residual storage before highdepth::decode (stripe_bytes + 2*bw*bh + 2*bw).
    const uint64_t highdepth_extra = (channels == 1u) ? 0u
        : (uint64_t(bw) * bh * 2u + uint64_t(bw) * 2u);
    const uint64_t decode_peak = sat_add(sat_add(stripe_bytes, highdepth_extra), uint64_t(mib));
    return sat_add(sat_add(input_peak, temp_peak), decode_peak);
}

constexpr uint32_t worker_thread_limit(uint64_t working) noexcept {
    return static_cast<uint32_t>(std::max<uint64_t>(1u, (uint64_t(768) * mib) / std::max<uint64_t>(1u, working)));
}

static_assert(worker_thread_limit(zxi16_mode2_worker_working_bytes(
                  8192, 1024, 4, 16, true, uint64_t(64) * mib + 1u, true)) == 3u);
static_assert(uint64_t(worker_thread_limit(zxi16_mode2_worker_working_bytes(
                  8192, 1024, 4, 16, true, uint64_t(64) * mib + 1u, true))) *
              zxi16_mode2_worker_working_bytes(
                  8192, 1024, 4, 16, true, uint64_t(64) * mib + 1u, true) <= uint64_t(768) * mib);
static_assert(worker_thread_limit(zxi16_mode2_worker_working_bytes(
                  8392, 166, 3, 16, true, uint64_t(6500000), false)) >= 16u);
static_assert(worker_thread_limit(zxi16_mode2_worker_working_bytes(
                  16384, 4096, 4, 16, true, UINT64_MAX, true)) == 1u);

void decode_pixels(View compressed, Mutable dest, uint32_t w, uint32_t h,
                   const zxi_image_info& info, Byte mode, bool tiled,
                   zx16::DecodeScratch* zxi16_scratch) {
    try {
        if (tiled) {
            zxw102::decode_tile(compressed, w, h, dest);
        } else if (info.depth == 8) {
            zx8::decode_stripe(compressed, dest, w, h, info.channels, mode);
        } else {
            const uint32_t channels = info.channels;
            const size_t count = dest.size() / sizeof(uint16_t);
            if (reinterpret_cast<uintptr_t>(dest.data()) % alignof(uint16_t) == 0) {
                zx16::decode_stripe(compressed, {reinterpret_cast<uint16_t*>(dest.data()), count},
                                   w, h, channels, mode, zxi16_scratch);
            } else {
                std::vector<uint16_t> words(count);
                zx16::decode_stripe(compressed, words, w, h, channels, mode, zxi16_scratch);
                std::memcpy(dest.data(), words.data(), dest.size());
            }
        }
    } catch (const std::runtime_error& error) {
        throw Error(ZXI_CORRUPT, error.what());
    }
}
}

void validate_layout(uint32_t w, uint32_t h, uint32_t channels, uint32_t depth,
                     uint32_t alpha, zxi_status invalid) {
    require(w && h && w <= max_dimension && h <= max_dimension, invalid, "Invalid image dimensions");
    require(((channels == 3 || channels == 4) && (depth == 8 || depth == 16)) ||
            (channels == 1 && depth == 16), invalid,
            "Expected 8- or 16-bit RGB or RGBA");
    require(alpha <= ZXI_ALPHA_STRAIGHT && (channels == 4 || alpha == ZXI_ALPHA_NONE), invalid,
            "Invalid alpha association");
}

size_t pixel_bytes(uint32_t channels, uint32_t depth) { return size_t(channels) * (depth / 8); }

size_t row_bytes(uint32_t width, uint32_t channels, uint32_t depth) {
    return product(width, pixel_bytes(channels, depth));
}

size_t span_length(size_t stride, size_t row, uint32_t height) {
    return add(product(stride, height - 1), row);
}

Destination destination_for(void* data, size_t length, size_t stride,
                            uint32_t width, uint32_t height, size_t pixel_size) {
    const auto row = product(width, pixel_size);
    if (!stride) stride = row;
    require(stride >= row, ZXI_INVALID_ARGUMENT, "Output stride is shorter than one row");
    const auto bytes = span_length(stride, row, height);
    require(data && length >= bytes, ZXI_BUFFER_TOO_SMALL, "Output pixel buffer is too short");
    return {{static_cast<Byte*>(data), bytes}, stride};
}

zxi_rect region_for(uint32_t width, uint32_t height, const zxi_rect* region) {
    if (!region) return {0,0,width,height};
    const auto r = *region;
    require(r.width && r.height && r.x < width && r.y < height && r.width <= width-r.x
            && r.height <= height-r.y, ZXI_INVALID_ARGUMENT, "Region is outside the image");
    return r;
}

Raster::Raster(Slice data) : data_(std::move(data)) {
    Bytes scratch;
    require(data_.size >= 8, ZXI_CORRUPT, "Incomplete raster signature");
    const auto tag = data_.get(0, 8, scratch);
    tiled_ = std::equal(legacy_magic.begin(), legacy_magic.end(), tag.begin());
    require(tiled_ || std::equal(magic.begin(), magic.end(), tag.begin()), ZXI_UNSUPPORTED,
            "Unsupported ZXI raster signature");
    uint64_t icc_offset;
    uint64_t directory_offset;
    size_t word;
    uint32_t count;
    if (tiled_) {
        const auto width = static_cast<uint32_t>(le(tag,4,4));
        const auto tail = data_.get(8, 16, scratch);
        require(std::equal(legacy_layout.begin(), legacy_layout.end(), tail.begin()+4), ZXI_UNSUPPORTED,
                "Unsupported ZXTI RGB layout");
        info = {width, static_cast<uint32_t>(le(tail,0,4)),
                3, 8, 0, 0, le(tail,12,4)};
        // Reading another part can invalidate the file-backed scratch view.
        validate_layout(info.width, info.height, 3, 8, 0, ZXI_CORRUPT);
        icc_offset = 24;
        const auto geometry = data_.get(icc_offset + info.icc_size, 12, scratch);
        tile_width_ = static_cast<uint32_t>(le(geometry,0,4));
        info.stripe_rows = static_cast<uint32_t>(le(geometry,4,4));
        require(tile_width_ == std::min(info.width,512u) && info.stripe_rows == std::min(info.height,512u),
                ZXI_UNSUPPORTED, "Unsupported ZXTI tile size");
        tile_columns_ = count_for(info.width,tile_width_);
        count = tile_columns_ * count_for(info.height,info.stripe_rows);
        require(count == le(geometry,8,4), ZXI_CORRUPT, "Invalid ZXTI tile count");
        directory_offset = icc_offset + info.icc_size + 12;
        word = 4;
    } else {
        const auto h = data_.get(8, 24, scratch);
        info = {static_cast<uint32_t>(le(h,0,4)), static_cast<uint32_t>(le(h,4,4)),
                h[16], h[17], h[18], static_cast<uint32_t>(le(h,8,4)), le(h,12,4)};
        validate_layout(info.width, info.height, info.channels, info.depth, info.alpha, ZXI_UNSUPPORTED);
        mode_ = h[19];
        const auto flags = le(h,20,4);
        require((flags & ~uint64_t(zx_display_metadata::raster_flag)) == 0,
                ZXI_UNSUPPORTED, "Unknown required ZXI header bits");
        require(info.stripe_rows && info.stripe_rows <= info.height, ZXI_CORRUPT, "Invalid stripe height");
        const auto row = row_bytes(info.width,info.channels,info.depth);
        require(product(row, info.stripe_rows) <= zx16::file_limit, ZXI_UNSUPPORTED,
                "Strip pixel buffer exceeds 1 GiB");
        require((info.depth == 8 && (mode_ == 0 || mode_ == 3 || (mode_ == 1 && info.channels == 3)))
                || (info.depth == 16 && (mode_ == 0 || mode_ == 2)), ZXI_UNSUPPORTED,
                "Unsupported ZXI stripe mode");
        icc_offset = 32;
        directory_offset = icc_offset + info.icc_size;
        if (flags) {
            const auto extension = data_.get(directory_offset,zx_display_metadata::wire_size,scratch);
            require(zx_display_metadata::decode(extension,display_metadata) &&
                    (!(display_metadata.flags & ZX_IMAGE_WINDOW) || (info.channels==1 && info.depth==16)),
                    ZXI_CORRUPT,"Invalid ZXI display metadata");
            directory_offset += extension.size();
        }
        word = 8;
        count = count_for(info.height,info.stripe_rows);
    }
    const auto directory_size = product(count, word);
    metadata_bytes = directory_offset + directory_size;
    require(metadata_bytes <= data_.size, ZXI_CORRUPT, "Truncated raster directory");
    const auto profile = data_.get(icc_offset, host_size(info.icc_size), scratch);
    if (!profile.empty()) icc.assign(profile.begin(), profile.end());
    const auto lengths = data_.get(directory_offset, directory_size, scratch);
    parts_.reserve(count);
    uint64_t offset = metadata_bytes;
    for (uint32_t i = 0; i < count; ++i) {
        const auto bytes = le(lengths, i*word, word);
        require(bytes && bytes <= data_.size-offset, ZXI_CORRUPT, "Invalid stripe byte range");
        parts_.push_back({offset,host_size(bytes)});
        offset += bytes;
    }
    require(offset == data_.size, ZXI_CORRUPT, "Unexpected data after raster payloads");
}

struct Raster::WorkerScratch {
    std::unique_ptr<Byte[]> input_buf;
    size_t input_cap = 0;
    std::unique_ptr<Byte[]> temp_buf;
    size_t temp_cap = 0;
    zx16::DecodeScratch zxi16;
};

void Raster::decode(const Job& job, const zxi_rect& r, const Destination& dest, WorkerScratch& ws) const {
    const auto b = job.bounds;
    const auto pixel = pixel_bytes(info.channels, info.depth);
    const auto row = product(b.width, pixel);
    const auto part = parts_[job.index];
    const auto encoded = data_.get_into(part.offset, part.bytes, ws.input_buf, ws.input_cap);
    const auto left = std::max(b.x,r.x), top = std::max(b.y,r.y);
    const auto w = std::min(b.x+b.width,r.x+r.width)-left;
    const auto h = std::min(b.y+b.height,r.y+r.height)-top;
    auto* d = dest.bytes.data() + (top-r.y)*dest.stride + (left-r.x)*pixel;
    const auto size = product(row,b.height);
    const bool aligned = (info.depth != 16) || (reinterpret_cast<uintptr_t>(d) % alignof(uint16_t) == 0);
    if (w == b.width && h == b.height && dest.stride == row && aligned) {
        decode_pixels(encoded, {d,size}, b.width, b.height, info, mode_, tiled_, &ws.zxi16);
        return;
    }
    if (ws.temp_cap < size) {
        ws.temp_buf.reset();
        ws.temp_cap = 0;
        ws.temp_buf = std::make_unique_for_overwrite<Byte[]>(size);
        ws.temp_cap = size;
    }
    decode_pixels(encoded, {ws.temp_buf.get(),size}, b.width, b.height, info, mode_, tiled_, &ws.zxi16);
    const auto* s = ws.temp_buf.get() + (top-b.y)*row + (left-b.x)*pixel;
    const auto copy = product(w,pixel);
    for (uint32_t j = 0; j < h; ++j) std::memcpy(d+j*dest.stride, s+j*row, copy);
}

void Raster::read(const zxi_rect& r, const Settings& options, const Destination& dest,
                  zxi_read_stats* stats) const {
    const auto bw = tiled_ ? tile_width_ : info.width;
    const auto bh = info.stripe_rows;
    const auto cols = tiled_ ? tile_columns_ : 1u;
    const auto x0 = r.x / bw, x1 = (r.x+r.width-1) / bw;
    const auto y0 = r.y / bh, y1 = (r.y+r.height-1) / bh;
    const auto nx = x1 - x0 + 1;
    const auto count = nx * (y1-y0+1);
    uint64_t encoded_bytes = 0;
    size_t max_part_bytes = 0;
    if (stats || (info.depth == 16 && mode_ == 2)) {
        for (uint32_t y = y0; y <= y1; ++y) {
            for (uint32_t x = x0; x <= x1; ++x) {
                const size_t part_bytes = parts_[y * cols + x].bytes;
                encoded_bytes += part_bytes;
                max_part_bytes = std::max(max_part_bytes, part_bytes);
            }
        }
    }
    uint64_t working = uint64_t(bw) * bh * pixel_bytes(info.channels, info.depth) * 8u;
    if (info.depth == 16 && mode_ == 2) {
        const bool file_or_cb = data_.source->memory.empty();
        const uint64_t full_row = uint64_t(info.width) * pixel_bytes(info.channels, info.depth);
        const bool exact_full_stripes = (r.x == 0 && r.width == info.width && dest.stride == full_row &&
                                         (r.y % bh) == 0 &&
                                         (r.y + r.height == info.height || (r.y + r.height) % bh == 0));
        const bool aligned_dest = (reinterpret_cast<uintptr_t>(dest.bytes.data()) % alignof(uint16_t) == 0) &&
                                  (dest.stride % alignof(uint16_t) == 0);
        const bool needs_temp = !(exact_full_stripes && aligned_dest);
        working = zxi16_mode2_worker_working_bytes(
            bw, bh, info.channels, info.depth, file_or_cb, uint64_t(max_part_bytes), needs_temp);
    }
    const auto thread_limit = worker_thread_limit(working);
    // For sparse v1 layers r is already clipped to the stored overlap.
    const auto covered = zxdec_internal::covered_extent(x0, x1, bw, info.width) *
                         zxdec_internal::covered_extent(y0, y1, bh, info.height);
    const auto workers = zxdec_internal::read_workers(std::min(options.threads, thread_limit),
                                                      count, covered, pixel_bytes(info.channels, info.depth));
    parallel_with_state(count, workers, [] { return WorkerScratch{}; },
                        [&](uint32_t i, WorkerScratch& ws) {
        const auto x = x0 + i % nx, y = y0 + i / nx;
        const auto px = x*bw, py = y*bh;
        decode({y*cols+x,{px,py,std::min(bw,info.width-px),std::min(bh,info.height-py)}}, r, dest, ws);
    });
    if (stats) *stats = {metadata_bytes, encoded_bytes, count, static_cast<uint32_t>(parts_.size())};
}
}

