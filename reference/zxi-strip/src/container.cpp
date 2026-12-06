#include "checked.hpp"
#include "highdepth/highdepth.hpp"
#include "tight/tight.hpp"
#include "workers.hpp"

#include <array>
#include <atomic>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <mutex>
#include <span>
#include <thread>

namespace zxi_strip {
namespace {

using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using detail::get_le;
using detail::put_le;

constexpr std::array<Byte, 8> magic = {'Z', 'X', 'I', '2', '7', 'S', '\r', '\n'};
constexpr std::size_t header_size = 32;
constexpr Byte highdepth_mode = 0;
constexpr Byte tight_mode = 1;

tight::Simd tight_simd(Simd simd) {
    switch (simd) {
        case Simd::automatic: return tight::Simd::automatic;
        case Simd::scalar: return tight::Simd::scalar;
        case Simd::avx2: return tight::Simd::avx2;
        case Simd::avx512: return tight::Simd::avx512;
    }
    throw std::runtime_error("Invalid SIMD mode");
}

unsigned thread_count(const Options& options) {
    return options.threads ? options.threads : std::max(1u, std::thread::hardware_concurrency());
}

template <class Job>
void for_stripes(std::uint32_t count, unsigned threads, const Job& job) {
    const auto workers = std::min(count, threads);
    const unsigned inner_threads = threads / workers;
    if (workers == 1) {
        for (std::uint32_t index = 0; index < count; ++index) {
            job(index, inner_threads);
        }
        return;
    }
    std::atomic<std::uint64_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex failure_mutex;
    std::exception_ptr failure;
    auto work = [&] {
        try {
            while (!failed.load(std::memory_order_relaxed)) {
                const auto index = next.fetch_add(1, std::memory_order_relaxed);
                if (index >= count) {
                    return;
                }
                job(static_cast<std::uint32_t>(index), inner_threads);
            }
        } catch (...) {
            std::lock_guard lock(failure_mutex);
            if (!failure) {
                failure = std::current_exception();
            }
            failed.store(true, std::memory_order_relaxed);
        }
    };
    {
        detail::Workers pool(workers - 1);
        for (unsigned worker = 1; worker < workers; ++worker) {
            pool.start(work);
        }
        work();
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

void read_bytes(std::istream& stream, std::span<Byte> bytes) {
    if (bytes.size() > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::runtime_error("Read exceeds stream limit");
    }
    if (!bytes.empty() && !stream.read(reinterpret_cast<char*>(bytes.data()),
                                       static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Incomplete ZXI file");
    }
}

void write_bytes(std::ostream& stream, std::span<const Byte> bytes) {
    if (bytes.size() > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::runtime_error("Write exceeds stream limit");
    }
    if (!bytes.empty()) {
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
}

std::uint32_t stripe_count(std::uint32_t height, std::uint32_t strip_rows) {
    return (height - 1) / strip_rows + 1;
}

std::uint32_t default_stripe_rows(std::uint32_t height, bool tight) {
    constexpr std::uint32_t nominal = 1024, workers = 3;
    if (!tight || height <= nominal * workers) return std::min(nominal, height);
    // Keep complete groups of workers, independent of the active thread count.
    // Four-row alignment preserves the geometry of both lifting levels.
    const auto tasks = ((stripe_count(height, nominal) + workers - 1) / workers) * workers;
    return (stripe_count(height, tasks) + 3) & ~3u;
}

}

Simd resolved_simd(Simd requested) {
    switch (tight::resolve_simd(tight_simd(requested))) {
        case tight::Simd::scalar: return Simd::scalar;
        case tight::Simd::avx2: return Simd::avx2;
        case tight::Simd::avx512: return Simd::avx512;
        case tight::Simd::automatic: break;
    }
    throw std::runtime_error("SIMD mode did not resolve");
}

void save(const std::filesystem::path& path, const Image& image, const Options& options) {
    detail::validate_layout(image);
    const auto stride = detail::row_bytes(image);
    if (image.icc.size() > UINT32_MAX ||
        image.pixels.size() != detail::multiply(stride, image.height)) {
        throw std::runtime_error("Invalid ZXI input data");
    }
    const Byte mode = image.depth == 8 && image.channels == 3 ? tight_mode : highdepth_mode;
    const auto rows_per_stripe = options.strip_rows ? std::min(options.strip_rows, image.height)
                                                     : default_stripe_rows(image.height, mode == tight_mode);
    detail::check_stripe_bounds(image, rows_per_stripe);
    const auto count = stripe_count(image.height, rows_per_stripe);
    const auto simd = tight_simd(options.simd);
    std::vector<Bytes> stripes(count);
    for_stripes(count, thread_count(options), [&](std::uint32_t index, unsigned inner_threads) {
        const auto first_row = index * rows_per_stripe;
        const auto rows = std::min(rows_per_stripe, image.height - first_row);
        const auto bytes = std::span<const Byte>(image.pixels).subspan(first_row * stride, rows * stride);
        if (mode == tight_mode) {
            stripes[index] = tight::encode8(bytes, image.width, rows, inner_threads, simd);
            return;
        }
        std::vector<std::uint16_t> samples(detail::multiply(detail::multiply(image.width, rows), image.channels));
        if (image.depth == 8) {
            std::copy(bytes.begin(), bytes.end(), samples.begin());
        } else {
            for (std::size_t i = 0; i < samples.size(); ++i) {
                samples[i] = static_cast<std::uint16_t>(get_le(bytes.data() + 2 * i, 2));
            }
        }
        stripes[index] = highdepth::encode(samples, image.width, rows, image.channels, image.depth);
    });

    std::array<Byte, header_size> header{};
    std::copy(magic.begin(), magic.end(), header.begin());
    put_le(header.data() + 8, image.width, 4);
    put_le(header.data() + 12, image.height, 4);
    put_le(header.data() + 16, rows_per_stripe, 4);
    put_le(header.data() + 20, image.icc.size(), 4);
    header[24] = image.channels;
    header[25] = image.depth;
    header[26] = image.alpha;
    header[27] = mode;

    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    write_bytes(out, header);
    write_bytes(out, image.icc);
    std::array<Byte, 8> size{};
    for (const auto& stripe : stripes) {
        if (stripe.empty()) {
            throw std::runtime_error("Empty compressed stripe");
        }
        put_le(size.data(), stripe.size(), 8);
        write_bytes(out, size);
    }
    for (const auto& stripe : stripes) {
        write_bytes(out, stripe);
    }
    out.close();
}

Image open(const std::filesystem::path& path, const Options& options, Region region, ReadStats* stats) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto end = in.tellg();
    if (end < static_cast<std::streamoff>(header_size)) {
        throw std::runtime_error("Could not read ZXI header");
    }
    const auto file_size = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
    in.seekg(0);
    std::array<Byte, header_size> header{};
    read_bytes(in, header);
    if (!std::equal(magic.begin(), magic.end(), header.begin()) || get_le(header.data() + 28, 4)) {
        throw std::runtime_error("Unsupported ZXI stripe format");
    }

    Image image;
    image.width = static_cast<std::uint32_t>(get_le(header.data() + 8, 4));
    image.height = static_cast<std::uint32_t>(get_le(header.data() + 12, 4));
    const auto strip_rows = static_cast<std::uint32_t>(get_le(header.data() + 16, 4));
    const auto icc_size = get_le(header.data() + 20, 4);
    image.channels = header[24];
    image.depth = header[25];
    image.alpha = header[26];
    detail::validate_layout(image);
    const auto mode = header[27];
    constexpr Byte family3_mode = 3;
    if (!strip_rows || strip_rows > image.height ||
        (mode != 0 && mode != tight_mode && mode != family3_mode) ||
        (mode == tight_mode && (image.depth != 8 || image.channels != 3)) ||
        (mode == family3_mode && image.depth != 8)) {
        throw std::runtime_error("Unsupported ZXI stripe layout");
    }
    detail::check_stripe_bounds(image, strip_rows);
    region = detail::check_region(image, region);
    const auto count = stripe_count(image.height, strip_rows);
    const auto directory_size = static_cast<std::uint64_t>(count) * 8;
    const auto prefix_size = header_size + icc_size + directory_size;
    if (prefix_size > file_size || directory_size > SIZE_MAX) {
        throw std::runtime_error("Incomplete ZXI directory");
    }

    image.icc.resize(static_cast<std::size_t>(icc_size));
    read_bytes(in, image.icc);
    Bytes directory(static_cast<std::size_t>(directory_size));
    read_bytes(in, directory);
    const auto first = region.y / strip_rows;
    const auto last = (region.y + region.height - 1) / strip_rows;
    const auto selected_count = last - first + 1;
    struct StripeLocation { std::uint64_t offset; std::size_t length; };
    std::vector<StripeLocation> stripes;
    stripes.reserve(selected_count);
    auto position = prefix_size;
    auto bytes_read = prefix_size;
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto size = get_le(directory.data() + static_cast<std::size_t>(index) * 8, 8);
        if (!size || size > file_size - position || size > SIZE_MAX) {
            throw std::runtime_error("Invalid ZXI stripe length");
        }
        if (index >= first && index <= last) {
            stripes.push_back({position,static_cast<std::size_t>(size)});
            bytes_read += size;
        }
        position += size;
    }
    if (position != file_size) {
        throw std::runtime_error("Trailing data after ZXI stripes");
    }
    std::mutex input_mutex;
    const auto bytes_per_pixel = detail::pixel_bytes(image);
    const auto source_stride = detail::row_bytes(image);
    const auto destination_stride = detail::multiply(region.width, bytes_per_pixel);
    image.pixels.resize(detail::multiply(destination_stride, region.height));
    const auto simd = tight_simd(options.simd);
    for_stripes(selected_count, thread_count(options), [&](std::uint32_t local, unsigned inner_threads) {
        const auto y = (local + first) * strip_rows;
        const auto rows = std::min(strip_rows, image.height - y);
        const auto bottom = std::min(y + rows, region.y + region.height);
        const auto top = std::max(y, region.y);
        auto* dest = image.pixels.data() + (top - region.y) * destination_stride;
        const auto stripe = stripes[local];
        const auto compressed = std::make_unique_for_overwrite<Byte[]>(stripe.length);
        const std::span<Byte> bytes(compressed.get(),stripe.length);
        // Read only this job's interval while other workers decode their own.
        {
            std::lock_guard lock(input_mutex);
            in.seekg(static_cast<std::streamoff>(stripe.offset));
            read_bytes(in,bytes);
        }
        if (mode == family3_mode) {
            if (bytes.empty()) {
                throw std::runtime_error("Empty ZXI family 3 stripe");
            }
            if (bytes[0] != 0) {
                throw std::runtime_error("Unsupported ZXI family 3 method in standalone reference decoder (supports family 0, family 1 TW2 RGB8, and family 3 literal tag 0)");
            }
            const auto expected_bytes = detail::multiply(source_stride, rows);
            if (bytes.size() != 1 + expected_bytes) {
                throw std::runtime_error("Invalid ZXI family 3 literal stripe length");
            }
            const auto* src = bytes.data() + 1 + (top - y) * source_stride + region.x * bytes_per_pixel;
            if (source_stride == destination_stride) {
                std::memcpy(dest, src, (bottom - top) * source_stride);
                return;
            }
            for (auto row = 0u; row < bottom - top; ++row) {
                std::memcpy(dest + row * destination_stride, src + row * source_stride, destination_stride);
            }
            return;
        }
        if (mode == tight_mode) {
            if (source_stride == destination_stride && top == y && bottom - y == rows) {
                tight::decode8_into(bytes,image.width,rows,inner_threads,simd,{dest,rows*source_stride});
                return;
            }
            const auto decoded = tight::decode8(bytes, image.width, rows, inner_threads, simd);
            if (decoded.size() != detail::multiply(source_stride, rows)) {
                throw std::runtime_error("Invalid decoded RGB8 stripe");
            }
            const auto* src = decoded.data() + (top - y) * source_stride + region.x * bytes_per_pixel;
            if (source_stride == destination_stride) {
                std::memcpy(dest, src, (bottom - top) * source_stride);
                return;
            }
            for (auto row = 0u; row < bottom - top; ++row) {
                std::memcpy(dest + row * destination_stride, src + row * source_stride, destination_stride);
            }
            return;
        }

        const auto decoded = highdepth::decode(bytes, image.width, rows, image.channels, image.depth);
        const auto samples_per_row = detail::multiply(image.width, image.channels);
        if (decoded.size() != detail::multiply(samples_per_row, rows)) {
            throw std::runtime_error("Invalid decoded high-depth stripe");
        }
        const auto* src = decoded.data() + (top - y) * samples_per_row +
                          static_cast<std::size_t>(region.x) * image.channels;
        const auto width = static_cast<std::size_t>(region.width) * image.channels;
        for (auto row = 0u; row < bottom - top; ++row) {
            const auto* src_row = src + row * samples_per_row;
            auto* dest_row = dest + row * destination_stride;
            if (image.depth == 8) {
                std::transform(src_row, src_row + width, dest_row, [](std::uint16_t sample) {
                    return static_cast<Byte>(sample);
                });
            } else {
                for (std::size_t i = 0; i < width; ++i) {
                    put_le(dest_row + 2 * i, src_row[i], 2);
                }
            }
        }
    });
    image.width = region.width;
    image.height = region.height;
    if (stats) {
        *stats = {bytes_read, selected_count, count};
    }
    return image;
}

}
