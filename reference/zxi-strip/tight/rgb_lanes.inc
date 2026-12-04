namespace ZXI_STRIP_MODEL_NS {
namespace {

#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
using V = Words;

// A 16-pixel RGB block covers three 16-byte vectors. These inverse masks
// select one channel at a time without unaligned reads beyond the block.
template<int Block, int Channel, bool ToPlanar>
ZXI_STRIP_HOT __m128i shuffle_channel(__m128i bytes) {
    static constexpr auto order = [] {
        std::array<uint8_t,16> indices{};
        for (int i = 0; i < 16; ++i) {
            if constexpr (ToPlanar) {
                const int index = 3*i + Channel - 16*Block;
                indices[i] = index >= 0 && index < 16 ? static_cast<uint8_t>(index) : 128;
            } else {
                const int index = Block*16+i;
                indices[i] = index%3 == Channel ? static_cast<uint8_t>(index/3) : 128;
            }
        }
        return indices;
    }();
    return _mm_shuffle_epi8(bytes,_mm_loadu_si128(reinterpret_cast<const __m128i*>(order.data())));
}

template<int Index, bool ToPlanar>
ZXI_STRIP_HOT __m128i combine(__m128i a, __m128i b, __m128i c) {
    if constexpr (ToPlanar) {
        return _mm_or_si128(shuffle_channel<0,Index,true>(a),
               _mm_or_si128(shuffle_channel<1,Index,true>(b),shuffle_channel<2,Index,true>(c)));
    } else {
        return _mm_or_si128(shuffle_channel<Index,0,false>(a),
               _mm_or_si128(shuffle_channel<Index,1,false>(b),shuffle_channel<Index,2,false>(c)));
    }
}

ZXI_STRIP_HOT V load_channel(__m128i bytes) {
#if defined(ZXI_STRIP_AVX512_DOT)
    return {_mm512_cvtepu8_epi32(bytes)};
#else
    return {_mm256_cvtepu8_epi32(bytes)};
#endif
}

ZXI_STRIP_HOT __m128i byte_channel(V channel) {
#if defined(ZXI_STRIP_AVX512_DOT)
    return _mm512_cvtepi32_epi8(channel.value);
#else
    const auto words = _mm_packus_epi32(_mm256_castsi256_si128(channel.value),_mm256_extracti128_si256(channel.value,1));
    return _mm_packus_epi16(words,_mm_setzero_si128());
#endif
}

ZXI_STRIP_HOT void subtract_green(V r, V g, V b, int16_t* y, int16_t* co, int16_t* cg) {
    const auto orange = r-b;
    const auto mid = b+(orange>>1);
    const auto green = g-mid;
    (mid+(green>>1)).to_i16(y);
    orange.to_i16(co);
    green.to_i16(cg);
}

ZXI_STRIP_HOT void restore_green(const int16_t* y,const int16_t* co,const int16_t* cg,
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

void split_rgb(const uint8_t* rgb, std::size_t count, int16_t* y, int16_t* co, int16_t* cg) {
    std::size_t i = 0;
#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
    for (; i+16 <= count; i+=16) {
        const auto* input = rgb+3*i;
        const auto a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(input));
        const auto b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(input+16));
        const auto c = _mm_loadu_si128(reinterpret_cast<const __m128i*>(input+32));
        const auto r = combine<0,true>(a,b,c), g = combine<1,true>(a,b,c), blue = combine<2,true>(a,b,c);
        subtract_green(load_channel(r),load_channel(g),load_channel(blue),y+i,co+i,cg+i);
#if defined(ZXI_STRIP_AVX2_DOT)
        subtract_green(load_channel(_mm_srli_si128(r,8)),load_channel(_mm_srli_si128(g,8)),
                       load_channel(_mm_srli_si128(blue,8)),y+i+8,co+i+8,cg+i+8);
#endif
    }
#endif
    for (; i < count; ++i) {
        const int orange = int(rgb[3*i])-rgb[3*i+2], mid = rgb[3*i+2]+(orange>>1), green = rgb[3*i+1]-mid;
        y[i] = static_cast<int16_t>(mid+(green>>1));
        co[i] = static_cast<int16_t>(orange);
        cg[i] = static_cast<int16_t>(green);
    }
}

void merge_rgb(const int16_t* y, const int16_t* co, const int16_t* cg, std::size_t count, uint8_t* rgb) {
    std::size_t i = 0;
#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
    for (; i+16 <= count; i+=16) {
        __m128i r,g,b;
        restore_green(y+i,co+i,cg+i,r,g,b);
#if defined(ZXI_STRIP_AVX2_DOT)
        __m128i rh,gh,bh;
        restore_green(y+i+8,co+i+8,cg+i+8,rh,gh,bh);
        r = _mm_unpacklo_epi64(r,rh);
        g = _mm_unpacklo_epi64(g,gh);
        b = _mm_unpacklo_epi64(b,bh);
#endif
        auto* out = rgb+3*i;
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out),combine<0,false>(r,g,b));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+16),combine<1,false>(r,g,b));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+32),combine<2,false>(r,g,b));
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
