// SPDX-License-Identifier: Apache-2.0
// OIIO contract adapter verification test linking ONLY libzxdec.

#include "../examples/oiio_contract_adapter.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string to_utf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::vector<uint8_t> slurp(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot read " + p.string());
    const auto n = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> out(static_cast<size_t>(n));
    if (n > 0 && !f.read(reinterpret_cast<char*>(out.data()), n)) throw std::runtime_error("read failed");
    return out;
}

#define CHECK(cond, msg) do { if (!(cond)) throw std::runtime_error(std::string("OIIO CHECK FAILED: ") + (msg)); } while (0)

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) return 2;
        const std::filesystem::path dir(argv[1]);

        // 1. ZXI via file + tile check
        {
            oiio_contract::ZxImageInput in;
            oiio_contract::ImageSpec spec;
            CHECK(in.open(to_utf8(dir / "sample.zxi"), spec), in.last_error());
            CHECK(in.format() == ZXDEC_FORMAT_ZXI && spec.nchannels == 4 && !spec.icc_profile.empty(), "ZXI spec");
            std::vector<uint8_t> img(size_t(spec.width) * spec.height * spec.nchannels);
            CHECK(in.read_image(img.data(), img.size(), 2), in.last_error());
            std::vector<uint8_t> tile(32u * 24u * spec.nchannels);
            CHECK(in.read_tile(16, 12, 32, 24, tile.data(), tile.size(), 2), in.last_error());
            for (uint32_t y = 0; y < 24; ++y) {
                CHECK(std::memcmp(tile.data() + size_t(y) * 32 * 4,
                                  img.data() + (size_t(12 + y) * spec.width + 16) * 4, 32 * 4) == 0,
                      "ZXI OIIO tile mismatch");
            }
        }

        // 2. ZXIL via memory + multi-subimage + mip + tile
        {
            const auto bytes = slurp(dir / "sample.zxil");
            oiio_contract::ZxImageInput in;
            oiio_contract::ImageSpec spec;
            CHECK(in.open_memory(bytes.data(), bytes.size(), spec), in.last_error());
            CHECK(spec.subimages >= 2 && spec.miplevels >= 2, "ZXIL subimages/mips");
            std::vector<uint8_t> l0(size_t(spec.width) * spec.height * spec.nchannels);
            CHECK(in.read_image(l0.data(), l0.size(), 2), in.last_error());
            std::vector<uint8_t> tile(32u * 32u * spec.nchannels);
            CHECK(in.read_tile(16, 16, 32, 32, tile.data(), tile.size(), 2), in.last_error());
            for (uint32_t y = 0; y < 32; ++y) {
                CHECK(std::memcmp(tile.data() + size_t(y) * 32 * 4,
                                  l0.data() + (size_t(16 + y) * spec.width + 16) * 4, 32 * 4) == 0,
                      "ZXIL OIIO tile mismatch");
            }
            oiio_contract::ImageSpec spec1;
            CHECK(in.seek_subimage(1, 0, spec1), in.last_error());
            CHECK(spec1.x == 16 && spec1.y == 12 && spec1.width == 64 && spec1.height == 48, "ZXIL subimage 1");
            std::vector<uint8_t> l1(size_t(spec1.width) * spec1.height * spec1.nchannels);
            CHECK(in.read_image(l1.data(), l1.size(), 2), in.last_error());
        }

        // 3. ZXF multi-channel mixed-precision HDR + EXR attributes + tile + planar->interleaved
        {
            oiio_contract::ZxImageInput in;
            oiio_contract::ImageSpec spec;
            CHECK(in.open(to_utf8(dir / "sample.zxf"), spec), in.last_error());
            CHECK(spec.nchannels == 5 && spec.channelnames.size() == 5 &&
                  spec.channelformats.size() == 5 && spec.channel_bytes.size() == 5 &&
                  spec.planar && !spec.exr_attributes.empty(), "ZXF spec");
            // Derive exact planar capacities strictly from public per-channel metadata (zero hardcoded bpp).
            size_t half_count = 0, float_count = 0;
            size_t z_idx = 5;
            for (size_t c = 0; c < spec.channelformats.size(); ++c) {
                if (spec.channelformats[c] == ZXDEC_SAMPLE_F16) {
                    CHECK(spec.channel_bytes[c] == 2u, "HALF channel must be 2 bytes");
                    ++half_count;
                } else if (spec.channelformats[c] == ZXDEC_SAMPLE_F32) {
                    CHECK(spec.channel_bytes[c] == 4u, "FLOAT channel must be 4 bytes");
                    ++float_count;
                }
                if (spec.channelnames[c] == "Z") z_idx = c;
            }
            CHECK(half_count == 4u && float_count == 1u && z_idx < 5u &&
                  spec.channelformats[z_idx] == ZXDEC_SAMPLE_F32, "ZXF mixed HALF+FLOAT per-channel types");

            const size_t full_bytes = spec.image_bytes(static_cast<uint32_t>(spec.width),
                                                       static_cast<uint32_t>(spec.height));
            std::vector<uint8_t> img(full_bytes);
            CHECK(in.read_image(img.data(), img.size(), 2), in.last_error());

            const uint32_t tx = 16u, ty = 8u, tw = 32u, th = 24u;
            const size_t tile_bytes = spec.image_bytes(tw, th);
            std::vector<uint8_t> tile(tile_bytes);
            CHECK(in.read_tile(tx, ty, tw, th, tile.data(), tile.size(), 2), in.last_error());

            // Verify ALL 5 channels (4 HALF + 1 FLOAT Z) using spec.plane_offset & spec.channel_bytes
            for (size_t c = 0; c < spec.channel_bytes.size(); ++c) {
                const size_t cb = spec.channel_bytes[c];
                const size_t full_off = spec.plane_offset(c, static_cast<uint32_t>(spec.width),
                                                          static_cast<uint32_t>(spec.height));
                const size_t tile_off = spec.plane_offset(c, tw, th);
                const size_t full_row = spec.plane_row_stride(c, static_cast<uint32_t>(spec.width));
                const size_t tile_row = spec.plane_row_stride(c, tw);
                for (uint32_t y = 0; y < th; ++y) {
                    CHECK(std::memcmp(tile.data() + tile_off + size_t(y) * tile_row,
                                      img.data() + full_off + size_t(ty + y) * full_row + size_t(tx) * cb,
                                      tile_row) == 0,
                          "ZXF OIIO tile mismatch on channel " + spec.channelnames[c]);
                }
            }

            // Verify planar -> interleaved conversion helper preserves exact per-channel mixed-width samples
            std::vector<uint8_t> interleaved(tile_bytes);
            std::string conv_err;
            CHECK(oiio_contract::convert_planar_to_interleaved(
                      spec, tw, th, tile.data(), tile.size(),
                      interleaved.data(), interleaved.size(), conv_err), conv_err);
            const size_t pix_stride = spec.pixel_bytes();
            size_t ch_off_in_px = 0;
            for (size_t c = 0; c < spec.channel_bytes.size(); ++c) {
                const size_t cb = spec.channel_bytes[c];
                const size_t plane_off = spec.plane_offset(c, tw, th);
                for (size_t p = 0; p < size_t(tw) * th; ++p) {
                    CHECK(std::memcmp(interleaved.data() + p * pix_stride + ch_off_in_px,
                                      tile.data() + plane_off + p * cb, cb) == 0,
                          "ZXF planar->interleaved conversion mismatch");
                }
                ch_off_in_px += cb;
            }
        }

        // 4. ZXRAW sensor u16 full frame and partial tile
        {
            oiio_contract::ZxImageInput in;
            oiio_contract::ImageSpec spec;
            CHECK(in.open(to_utf8(dir / "sample.zxraw"), spec), in.last_error());
            CHECK(spec.sample_type == ZXDEC_SAMPLE_U16 && spec.nchannels == 1, "ZXRAW spec");
            std::vector<uint16_t> img(size_t(spec.width) * spec.height);
            CHECK(in.read_image(img.data(), img.size() * 2, 2), in.last_error());
            std::vector<uint16_t> tile(32u * 32u);
            CHECK(in.read_tile(16, 16, 32, 32, tile.data(), tile.size() * 2, 2), in.last_error());
            for (size_t y = 0; y < 32; ++y)
                CHECK(!std::memcmp(tile.data() + y * 32, img.data() + (y + 16) * spec.width + 16, 64),
                      "ZXRAW tile mismatch");
        }

        std::cout << "test_oiio_contract PASS (ZXI + ZXIL + ZXF + ZXRAW)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
