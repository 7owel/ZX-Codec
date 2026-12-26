// SPDX-License-Identifier: Apache-2.0
namespace W271_MODEL_NS {
namespace {

#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
using V = Words;

// A 16-pixel RGB block covers three 16-byte vectors. These inverse masks
// select one channel at a time without unaligned reads beyond the block.
template<int Block, int Channel>
W272_HOT __m128i shuffle_channel(__m128i bytes) {
    static constexpr auto order = [] {
        std::array<uint8_t,16> indices{};
        for (int i = 0; i < 16; ++i) {
            const int index = Block*16+i;
            indices[i] = index%3 == Channel ? static_cast<uint8_t>(index/3) : 128;
        }
        return indices;
    }();
    return _mm_shuffle_epi8(bytes,_mm_loadu_si128(reinterpret_cast<const __m128i*>(order.data())));
}

template<int Index>
W272_HOT __m128i combine(__m128i a, __m128i b, __m128i c) {
    return _mm_or_si128(shuffle_channel<Index,0>(a),
           _mm_or_si128(shuffle_channel<Index,1>(b),shuffle_channel<Index,2>(c)));
}

W272_HOT __m128i byte_channel(V channel) {
#if defined(W271_AVX512_DOT)
    return _mm512_cvtepi32_epi8(channel.value);
#else
    const auto words = _mm_packus_epi32(_mm256_castsi256_si128(channel.value),_mm256_extracti128_si256(channel.value,1));
    return _mm_packus_epi16(words,_mm_setzero_si128());
#endif
}

W272_HOT void restore_green(const int16_t* y,const int16_t* co,const int16_t* cg,
                            __m128i& r,__m128i& g,__m128i& b) {
    const auto orange = V::from_i16(co), green = V::from_i16(cg);
    const auto mid = V::from_i16(y)-(green>>1);
    const auto blue = mid-(orange>>1), red = blue+orange, restored_green = mid+green;
    const auto combined = red|restored_green|blue;
    if (V::any(V::either(combined < V::splat(0),V::splat(255) < combined))) {
        throw std::runtime_error("reconstructed color outside RGB8");
    }
    r = byte_channel(red);
    g = byte_channel(restored_green);
    b = byte_channel(blue);
}
#endif

}

void merge_rgb(const int16_t* y, const int16_t* co, const int16_t* cg, std::size_t count, uint8_t* rgb) {
    std::size_t i = 0;
#if defined(W271_AVX512_DOT) || defined(W271_AVX2_DOT)
    for (; i+16 <= count; i+=16) {
        __m128i r,g,b;
        restore_green(y+i,co+i,cg+i,r,g,b);
#if defined(W271_AVX2_DOT)
        __m128i rh,gh,bh;
        restore_green(y+i+8,co+i+8,cg+i+8,rh,gh,bh);
        r = _mm_unpacklo_epi64(r,rh);
        g = _mm_unpacklo_epi64(g,gh);
        b = _mm_unpacklo_epi64(b,bh);
#endif
        auto* out = rgb+3*i;
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out),combine<0>(r,g,b));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+16),combine<1>(r,g,b));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+32),combine<2>(r,g,b));
    }
#endif
    for (; i < count; ++i) {
        const int mid = y[i]-(cg[i]>>1), blue = mid-(co[i]>>1), red = blue+co[i], green = mid+cg[i];
        if (static_cast<unsigned>(red|green|blue) > 255) throw std::runtime_error("reconstructed color outside RGB8");
        rgb[3*i] = static_cast<uint8_t>(red);
        rgb[3*i+1] = static_cast<uint8_t>(green);
        rgb[3*i+2] = static_cast<uint8_t>(blue);
    }
}

}
