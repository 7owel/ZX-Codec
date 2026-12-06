#include "tiff.hpp"
#include "checked.hpp"

#include <array>
#include <bit>
#include <fstream>
#include <map>
#include <span>

namespace zxi_strip::tiff {
namespace {

using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using detail::put_le;

constexpr std::uint16_t byte_field = 1;
constexpr std::uint16_t short_field = 3;
constexpr std::uint16_t long_field = 4;
constexpr std::uint16_t undefined_field = 7;

enum Tag : std::uint16_t {
    Width = 256, Height = 257, Depth = 258, Compression = 259, Photometric = 262,
    FillOrder = 266, Offsets = 273, Orientation = 274, Channels = 277, Rows = 278,
    ByteCounts = 279, Planar = 284, Predictor = 317, ExtraSamples = 338,
    SampleFormat = 339, Profile = 34675,
};

struct Entry {
    std::uint16_t type;
    std::uint32_t count;
    std::array<Byte, 4> field;
};

class TiffReader {
public:
    explicit TiffReader(const std::filesystem::path& path) : input(path, std::ios::binary | std::ios::ate) {
        const auto end = input.tellg();
        if (end < std::streamoff{8}) {
            throw std::runtime_error("Could not read TIFF header");
        }
        size = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
        std::array<Byte, 8> header{};
        read_at(0, header);
        if (header[0] == 'I' && header[1] == 'I') {
            little = true;
        } else if (!(header[0] == 'M' && header[1] == 'M')) {
            throw std::runtime_error("Invalid TIFF byte order");
        }
        if (get(header.data() + 2, 2) != 42) {
            throw std::runtime_error("Expected a classic TIFF file");
        }
        const auto ifd = get(header.data() + 4, 4);
        std::array<Byte, 2> count_bytes{};
        if (ifd < 8) {
            throw std::runtime_error("Invalid TIFF image directory offset");
        }
        read_at(ifd, count_bytes);
        const auto count = get(count_bytes.data(), 2);
        Bytes directory(12 * count + 4);
        read_at(static_cast<std::uint64_t>(ifd) + 2, directory);
        if (get(directory.data() + 12 * count, 4)) {
            throw std::runtime_error("Expected a single-page TIFF");
        }
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto* record = directory.data() + 12 * i;
            Entry entry{static_cast<std::uint16_t>(get(record + 2, 2)), get(record + 4, 4), {}};
            std::copy_n(record + 8, 4, entry.field.begin());
            if (!entries.emplace(static_cast<std::uint16_t>(get(record, 2)), entry).second) {
                throw std::runtime_error("Duplicate TIFF tag");
            }
        }
    }

    std::uint32_t get(const Byte* data, unsigned width) const {
        if (little) {
            return static_cast<std::uint32_t>(detail::get_le(data, width));
        }
        std::uint32_t value = 0;
        for (unsigned i = 0; i < width; ++i) {
            value = (value << 8) | data[i];
        }
        return value;
    }

    void read_at(std::uint64_t offset, std::span<Byte> bytes) {
        if (offset > size || bytes.size() > size - offset ||
            bytes.size() > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max())) {
            throw std::runtime_error("TIFF read exceeds file bounds");
        }
        if (!bytes.empty()) {
            input.seekg(static_cast<std::streamoff>(offset));
            if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
                throw std::runtime_error("Incomplete TIFF data");
            }
        }
    }

    std::vector<std::uint32_t> values(Tag tag, std::uint32_t expected = 0) {
        const auto entry = entries.at(tag);
        if ((entry.type != short_field && entry.type != long_field) ||
            !entry.count || (expected && entry.count != expected)) {
            throw std::runtime_error("Invalid TIFF integer tag " + std::to_string(tag));
        }
        const auto unit = entry.type == short_field ? 2u : 4u;
        const auto bytes = field_data(entry, unit);
        std::vector<std::uint32_t> result(entry.count);
        for (std::size_t i = 0; i < result.size(); ++i) {
            result[i] = get(bytes.data() + unit * i, unit);
        }
        return result;
    }

    std::uint32_t value(Tag tag, std::uint32_t fallback = 0) {
        return entries.contains(tag) ? values(tag, 1).front() : fallback;
    }

    bool has(Tag tag) const { return entries.contains(tag); }

    Bytes profile() {
        const auto it = entries.find(Profile);
        if (it == entries.end()) {
            return {};
        }
        if (it->second.type != undefined_field && it->second.type != byte_field) {
            throw std::runtime_error("Invalid TIFF ICC tag");
        }
        return field_data(it->second, 1);
    }

    bool little = false;

private:
    Bytes field_data(const Entry& entry, unsigned unit) {
        const auto length = detail::multiply(entry.count, unit);
        if (length <= 4) {
            return Bytes(entry.field.begin(), entry.field.begin() + length);
        }
        const auto offset = get(entry.field.data(), 4);
        if (offset > size || length > size - offset) {
            throw std::runtime_error("TIFF tag points outside file");
        }
        Bytes result(length);
        read_at(offset, result);
        return result;
    }

    std::ifstream input;
    std::uint64_t size = 0;
    std::map<std::uint16_t, Entry> entries;
};

std::size_t packed_row_bytes(const Image& image) {
    const auto samples = detail::multiply(image.width, image.channels);
    // Four 10-bit samples occupy five bytes. Each row is rounded up separately.
    return detail::multiply(samples / 4, 5) + ((samples % 4) * 10 + 7) / 8;
}

void unpack10(std::span<const Byte> source, std::span<Byte> dest) {
    std::uint32_t bits = 0;
    unsigned pending = 0;
    std::size_t in = 0;
    for (std::size_t i = 0; i < dest.size(); i += 2) {
        while (pending < 10) {
            bits = (bits << 8) | source[in++];
            pending += 8;
        }
        pending -= 10;
        put_le(dest.data() + i, (bits >> pending) & 1023, 2);
    }
}

void pack10(std::span<const Byte> source, std::span<Byte> dest) {
    std::uint32_t bits = 0;
    unsigned pending = 0;
    std::size_t out = 0;
    for (std::size_t i = 0; i < source.size(); i += 2) {
        const auto value = detail::get_le(source.data() + i, 2);
        if (value > 1023) {
            throw std::runtime_error("Sample exceeds 10-bit range");
        }
        bits = (bits << 10) | static_cast<std::uint32_t>(value);
        pending += 10;
        while (pending >= 8) {
            pending -= 8;
            dest[out++] = static_cast<Byte>(bits >> pending);
        }
    }
    if (pending) {
        dest[out] = static_cast<Byte>(bits << (8 - pending));
    }
}

void write_bytes(std::ostream& out, std::span<const Byte> bytes) {
    if (bytes.size() > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::runtime_error("TIFF write exceeds stream size");
    }
    if (!bytes.empty()) {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
}

}

Image read(const std::filesystem::path& path) {
    TiffReader reader(path);
    if (reader.value(Compression, 1) != 1 || reader.value(Photometric) != 2 ||
        reader.value(Planar, 1) != 1 || reader.value(Orientation, 1) != 1 ||
        reader.value(FillOrder, 1) != 1 || reader.value(Predictor, 1) != 1) {
        throw std::runtime_error("Expected top-left uncompressed interleaved RGB(A) TIFF strips");
    }

    Image image;
    image.width = reader.value(Width);
    image.height = reader.value(Height);
    const auto channels = reader.value(Channels, 1);
    if (channels != 3 && channels != 4) {
        throw std::runtime_error("Expected three or four TIFF samples per pixel");
    }
    const auto depths = reader.values(Depth, channels);
    const auto depth = depths.front();
    if ((depth != 8 && depth != 10 && depth != 16) ||
        !std::all_of(depths.begin(), depths.end(), [depth](auto value) { return value == depth; })) {
        throw std::runtime_error("Expected uniform TIFF sample depth of 8, 10 or 16 bits");
    }
    if (reader.has(SampleFormat)) {
        const auto formats = reader.values(SampleFormat, channels);
        if (!std::all_of(formats.begin(), formats.end(), [](auto value) { return value == 1; })) {
            throw std::runtime_error("Expected unsigned integer TIFF samples");
        }
    }
    const auto alpha = reader.value(ExtraSamples);
    if (alpha > 2) {
        throw std::runtime_error("Unsupported TIFF alpha type");
    }
    image.channels = static_cast<Byte>(channels);
    image.depth = static_cast<Byte>(depth);
    image.alpha = static_cast<Byte>(alpha);
    detail::validate_layout(image);
    image.icc = reader.profile();
    const auto rows_per_strip = reader.value(Rows, image.height);
    if (!rows_per_strip) {
        throw std::runtime_error("Invalid TIFF strip height");
    }
    const auto count = (image.height - 1) / rows_per_strip + 1;
    const auto offsets = reader.values(Offsets, count);
    const auto sizes = reader.values(ByteCounts, count);

    const auto stride = detail::row_bytes(image);
    const auto stored_stride = depth == 10 ? packed_row_bytes(image) : stride;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto rows = std::min(rows_per_strip, image.height - i * rows_per_strip);
        if (sizes[i] != detail::multiply(stored_stride, rows)) {
            throw std::runtime_error("Incorrect byte size for uncompressed TIFF strip");
        }
    }
    image.pixels.resize(detail::multiply(stride, image.height));
    std::uint32_t first_row = 0;
    Bytes packed_row(depth == 10 ? stored_stride : 0);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto rows = std::min(rows_per_strip, image.height - first_row);
        auto dest = std::span<Byte>(image.pixels).subspan(first_row * stride, rows * stride);
        if (depth == 10) {
            for (std::uint32_t row = 0; row < rows; ++row) {
                reader.read_at(offsets[i] + row * static_cast<std::uint64_t>(stored_stride), packed_row);
                unpack10(packed_row, dest.subspan(row * stride, stride));
            }
        } else {
            reader.read_at(offsets[i], dest);
            if (depth == 16 && !reader.little) {
                for (std::size_t pos = 0; pos < dest.size(); pos += 2) {
                    std::swap(dest[pos], dest[pos + 1]);
                }
            }
        }
        first_row += rows;
    }
    return image;
}

void write(const std::filesystem::path& path, const Image& image) {
    detail::validate_layout(image);
    const auto stride = detail::row_bytes(image);
    const auto stored_stride = image.depth == 10 ? packed_row_bytes(image) : stride;
    const auto pixels_size = detail::multiply(stored_stride, image.height);
    if (image.pixels.size() != detail::multiply(stride, image.height) ||
        image.icc.size() > UINT32_MAX || pixels_size > UINT32_MAX) {
        throw std::runtime_error("Image exceeds classic TIFF storage limits");
    }

    const unsigned count = 11 + (image.channels == 4 ? 1 : 0) + (!image.icc.empty() ? 1 : 0);
    const auto depth_offset = 8u + 2u + 12u * count + 4u;
    const auto icc_offset = depth_offset + 2u * image.channels;
    const bool external_icc = image.icc.size() > 4;
    const auto pixel_offset = static_cast<std::uint64_t>(icc_offset) +
                              (external_icc ? image.icc.size() + (image.icc.size() & 1) : 0);
    if (pixel_offset + pixels_size > UINT32_MAX) {
        throw std::runtime_error("Output exceeds classic TIFF file size limit");
    }
    Bytes header(static_cast<std::size_t>(pixel_offset));
    header[0] = header[1] = 'I';
    put_le(header.data() + 2, 42, 2);
    put_le(header.data() + 4, 8, 4);
    put_le(header.data() + 8, count, 2);
    auto* entry = header.data() + 10;
    auto tag = [&](Tag key, unsigned type, unsigned items, std::uint64_t data) {
        put_le(entry, key, 2);
        put_le(entry + 2, type, 2);
        put_le(entry + 4, items, 4);
        put_le(entry + 8, data, 4);
        entry += 12;
    };
    tag(Width, long_field, 1, image.width);
    tag(Height, long_field, 1, image.height);
    tag(Depth, short_field, image.channels, depth_offset);
    tag(Compression, short_field, 1, 1);
    tag(Photometric, short_field, 1, 2);
    tag(Offsets, long_field, 1, pixel_offset);
    tag(Orientation, short_field, 1, 1);
    tag(Channels, short_field, 1, image.channels);
    tag(Rows, long_field, 1, image.height);
    tag(ByteCounts, long_field, 1, pixels_size);
    tag(Planar, short_field, 1, 1);
    if (image.channels == 4) {
        tag(ExtraSamples, short_field, 1, image.alpha);
    }
    if (!image.icc.empty()) {
        const auto data = external_icc ? icc_offset : detail::get_le(image.icc.data(), static_cast<unsigned>(image.icc.size()));
        tag(Profile, undefined_field, static_cast<unsigned>(image.icc.size()), data);
        if (external_icc) {
            std::copy(image.icc.begin(), image.icc.end(), header.begin() + icc_offset);
        }
    }
    for (unsigned i = 0; i < image.channels; ++i) {
        put_le(header.data() + depth_offset + 2 * i, image.depth, 2);
    }

    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    write_bytes(out, header);
    if (image.depth == 10) {
        Bytes packed(stored_stride);
        const std::span<const Byte> pixels(image.pixels);
        for (std::uint32_t row = 0; row < image.height; ++row) {
            pack10(pixels.subspan(row * stride, stride), packed);
            write_bytes(out, packed);
        }
    } else {
        write_bytes(out, image.pixels);
    }
    out.close();
}

}
