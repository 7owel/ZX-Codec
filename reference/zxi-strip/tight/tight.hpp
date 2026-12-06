#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace zxi_strip::tight {
enum class Simd { automatic, scalar, avx2, avx512 };
Simd resolve_simd(Simd requested);
std::vector<uint8_t> encode8(std::span<const uint8_t> pixels, uint32_t width, uint32_t rows, unsigned threads, Simd simd);
std::vector<uint8_t> decode8(std::span<const uint8_t> bytes, uint32_t width, uint32_t rows, unsigned threads, Simd simd);
void decode8_into(std::span<const uint8_t> bytes, uint32_t width, uint32_t rows, unsigned threads, Simd simd,
                  std::span<uint8_t> pixels);
}
