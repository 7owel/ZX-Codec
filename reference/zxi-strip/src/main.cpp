#include "checked.hpp"
#include "tiff.hpp"

#include <charconv>
#include <iostream>
#include <string>
#include <string_view>

namespace {

std::uint32_t number(std::string_view value, bool allow_zero = false) {
    std::uint32_t result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
        (!result && !allow_zero)) {
        throw std::runtime_error("Invalid numeric option");
    }
    return result;
}

zxi_strip::Simd simd_option(std::string_view option) {
    if (option == "auto") return zxi_strip::Simd::automatic;
    if (option == "scalar") return zxi_strip::Simd::scalar;
    if (option == "avx2") return zxi_strip::Simd::avx2;
    if (option == "avx512") return zxi_strip::Simd::avx512;
    throw std::runtime_error("Expected SIMD mode auto, scalar, avx2 or avx512");
}

const char* simd_name(zxi_strip::Simd mode) {
    switch (mode) {
        case zxi_strip::Simd::scalar: return "scalar";
        case zxi_strip::Simd::avx2: return "avx2";
        case zxi_strip::Simd::avx512: return "avx512bw";
        case zxi_strip::Simd::automatic: return "auto";
    }
    throw std::runtime_error("Unknown SIMD mode");
}

void verify(const std::filesystem::path& source, const std::filesystem::path& output, zxi_strip::Region box) {
    const auto original = zxi_strip::tiff::read(source);
    const auto result = zxi_strip::tiff::read(output);
    box = zxi_strip::detail::check_region(original, box);
    if (box.width != result.width || box.height != result.height || original.depth != result.depth ||
        original.channels != result.channels || original.alpha != result.alpha || original.icc != result.icc) {
        throw std::runtime_error("Image layout or ICC differs");
    }
    const auto pixel_size = zxi_strip::detail::pixel_bytes(original);
    const auto input_stride = zxi_strip::detail::row_bytes(original);
    const auto output_stride = zxi_strip::detail::row_bytes(result);
    for (std::uint32_t y = 0; y < box.height; ++y) {
        const auto* a = original.pixels.data() + (box.y + y) * input_stride + box.x * pixel_size;
        const auto* b = result.pixels.data() + y * output_stride;
        if (!std::equal(b, b + output_stride, a)) {
            throw std::runtime_error("Samples differ at output row " + std::to_string(y));
        }
    }
    std::cout << "{\"pixelExact\":true,\"iccExact\":true,\"samples\":"
              << static_cast<std::uint64_t>(box.width) * box.height * original.channels
              << ",\"iccBytes\":" << original.icc.size() << "}\n";
}

void usage() {
    std::cout << "zxi-strip encode <source.tif> <output.zxi> [--threads N] [--simd auto|scalar|avx2|avx512] [--strip-rows N]\n"
                 "zxi-strip decode <source.zxi> <output.tif> [--threads N] [--simd auto|scalar|avx2|avx512] [--roi X Y WIDTH HEIGHT] [--stats]\n"
                 "zxi-strip verify <source.tif> <output.tif> [--roi X Y WIDTH HEIGHT]\n"
                 "zxi-strip simd [auto|scalar|avx2|avx512]\n"
                 "zxi-strip --version\n";
}

template <class Char>
std::string ascii(const Char* value) {
    std::string result;
    for (; *value; ++value) {
        if (static_cast<unsigned>(*value) > 127) {
            throw std::runtime_error("Expected an ASCII command or option");
        }
        result.push_back(static_cast<char>(*value));
    }
    return result;
}

template <class Char>
int run(int argc, Char** argv) {
    try {
        if (argc == 1 || (argc == 2 && ascii(argv[1]) == "--help")) {
            usage();
            return argc == 2 ? 0 : 2;
        }
        if (argc == 2 && ascii(argv[1]) == "--version") {
            std::cout << "zxi-strip " ZXI_STRIP_VERSION "\n";
            return 0;
        }
        if ((argc == 2 || argc == 3) && ascii(argv[1]) == "simd") {
            const auto mode = argc == 3 ? simd_option(ascii(argv[2])) : zxi_strip::Simd::automatic;
            std::cout << simd_name(zxi_strip::resolved_simd(mode)) << '\n';
            return 0;
        }
        if (argc < 4) {
            throw std::runtime_error("Expected command, source file and output file");
        }
        const auto command = ascii(argv[1]);
        const bool encode = command == "encode";
        const bool decode = command == "decode";
        if (!encode && !decode && command != "verify") {
            throw std::runtime_error("Unknown command");
        }

        const std::filesystem::path source(argv[2]);
        const std::filesystem::path output(argv[3]);
        if ((encode || decode) && std::filesystem::exists(output) && std::filesystem::equivalent(source, output)) {
            throw std::runtime_error("Source and output are the same file");
        }
        zxi_strip::Options options;
        zxi_strip::Region box;
        bool show_stats = false;
        for (int i = 4; i < argc; ++i) {
            const auto arg = ascii(argv[i]);
            auto get_arg = [&] {
                if (++i >= argc) {
                    throw std::runtime_error("Missing value for " + arg);
                }
                return ascii(argv[i]);
            };
            if (arg == "--threads" && (encode || decode)) {
                options.threads = number(get_arg());
            } else if (arg == "--strip-rows" && encode) {
                options.strip_rows = number(get_arg());
            } else if (arg == "--simd" && (encode || decode)) {
                options.simd = simd_option(get_arg());
            } else if (arg == "--roi" && !encode) {
                box.x = number(get_arg(), true);
                box.y = number(get_arg(), true);
                box.width = number(get_arg());
                box.height = number(get_arg());
            } else if (arg == "--stats" && decode) {
                show_stats = true;
            } else {
                throw std::runtime_error("Unsupported option " + arg);
            }
        }

        if (encode) {
            zxi_strip::save(output, zxi_strip::tiff::read(source), options);
        } else if (decode) {
            zxi_strip::ReadStats stats;
            zxi_strip::tiff::write(output, zxi_strip::open(source, options, box, show_stats ? &stats : nullptr));
            if (show_stats) {
                std::cout << "{\"bytesRead\":" << stats.bytes << ",\"stripesRead\":" << stats.stripes
                          << ",\"totalStripes\":" << stats.total_stripes << "}\n";
            }
        } else {
            verify(source, output, box);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "zxi_strip: " << error.what() << '\n';
        return 1;
    }
}

}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return run(argc, argv); }
#else
int main(int argc, char** argv) { return run(argc, argv); }
#endif
