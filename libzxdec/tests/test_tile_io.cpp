// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
struct Input {
    std::vector<char> bytes;
    size_t calls = 0, fail = 0;
    static int read(void* user, uint64_t offset, void* dst, size_t length) {
        auto& in = *static_cast<Input*>(user);
        if (++in.calls == in.fail) return -1;
        if (offset > in.bytes.size() || length > in.bytes.size() - offset) return 1;
        std::memcpy(dst, in.bytes.data() + offset, length);
        return 0;
    }
};
}

int main() {
    std::ifstream file("sample.zxil", std::ios::binary);
    Input in;
    in.bytes.assign(std::istreambuf_iterator<char>(file), {});
    CHECK(in.bytes.size() >= 64 && in.bytes[4] == 2);
    zxdec_reader* reader = nullptr;
    auto open = [&] { return zxdec_open_callbacks(in.bytes.size(), Input::read, &in, &reader); };
    CHECK(open() == ZXDEC_OK);
    const size_t open_reads = in.calls;
    CHECK(open_reads >= 3);
    zxdec_close(reader);
    for (size_t i = 2; i <= open_reads; ++i) {
        in.calls = 0;
        in.fail = i; // Probe succeeded. Fail the header or a metadata read.
        CHECK(open() == ZXDEC_ERR_IO && !reader && *zxdec_last_error());
    }
    in.fail = 0;
    CHECK(open() == ZXDEC_OK);
    const zxdec_rect q{253,253,7,8};
    std::vector<uint8_t> pixels(q.width*q.height*4);
    auto crop = [&] {
        in.calls = 0;
        return zxdec_read_layer(reader,0,0,&q,pixels.data(),pixels.size(),0,4);
    };
    CHECK(crop() == ZXDEC_OK && in.calls >= 2);
    const auto expected = pixels;
    const size_t crop_reads = in.calls;
    for (size_t i = 1; i <= crop_reads; ++i) {
        in.fail = i; // Exercise the tile directory and payloads separately.
        CHECK(crop() == ZXDEC_ERR_IO && *zxdec_last_error());
        in.fail = 0;
        CHECK(crop() == ZXDEC_OK && pixels == expected);
    }
    zxdec_close(reader);
    in.bytes[6] = 127; // A genuine format error still reports corrupt input.
    CHECK(open() == ZXDEC_ERR_CORRUPT && !reader);
}
