// SPDX-License-Identifier: Apache-2.0
#include "zxi8.hpp"
#include "zxi16.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <immintrin.h>

namespace {
using Byte = uint8_t;

constexpr auto expanded = [] {
    std::array<uint64_t,256> t{};
    for(int i=1;i<256;++i) t[i]=(t[i/2]<<8)|(i&1);
    return t;
}();

void channel_back(const Byte* src,Byte* dst,int w,int h,int pitch) {
    const int area=w*h;
    for(int i=0;i<area;i+=8) {
        uint64_t packed=0;
        for(int b=0;b<8;++b) packed|=expanded[src[b*pitch+i/8]]<<b;
        const auto z=_mm_cvtsi64_si128(packed);
        auto d=_mm_xor_si128(_mm_and_si128(_mm_srli_epi16(z,1),_mm_set1_epi8(127)),
                             _mm_sub_epi8(_mm_setzero_si128(),_mm_and_si128(z,_mm_set1_epi8(1))));
        if(i+8<=area&&w>=8&&(i>=w||i+8<=w)) {
            if(i>=w) d=_mm_add_epi8(d,_mm_loadl_epi64(reinterpret_cast<const __m128i*>(dst+i-w)));
            _mm_storel_epi64(reinterpret_cast<__m128i*>(dst+i),d);
        } else {
            Byte out[8];
            _mm_storel_epi64(reinterpret_cast<__m128i*>(out),d);
            for(int j=0;j<8&&i+j<area;++j) dst[i+j]=Byte(out[j]+(i+j>=w?dst[i+j-w]:0));
        }
    }
}

template<int part,int channel> inline __m128i select(__m128i v) {
    alignas(16) static constexpr auto mask=[] {
        std::array<signed char,16> a{};
        for(int i=0;i<16;++i) a[i]=static_cast<signed char>((16*part+i)%3==channel?(16*part+i)/3:-1);
        return a;
    }();
    return _mm_shuffle_epi8(v,_mm_load_si128(reinterpret_cast<const __m128i*>(mask.data())));
}

template<int part> inline void emit_rgb(Byte* dst,__m128i r,__m128i g,__m128i b) {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst+16*part),
        _mm_or_si128(select<part,0>(r),_mm_or_si128(select<part,1>(g),select<part,2>(b))));
}

void merge_rgb(const Byte* g,const Byte* dr,const Byte* db,Byte* dst,int area) {
    int i=0;
    for(;i+16<=area;i+=16) {
        auto green=_mm_loadu_si128(reinterpret_cast<const __m128i*>(g+i));
        auto red=_mm_add_epi8(green,_mm_loadu_si128(reinterpret_cast<const __m128i*>(dr+i)));
        auto blue=_mm_add_epi8(green,_mm_loadu_si128(reinterpret_cast<const __m128i*>(db+i)));
        emit_rgb<0>(dst+3*i,red,green,blue);
        emit_rgb<1>(dst+3*i,red,green,blue);
        emit_rgb<2>(dst+3*i,red,green,blue);
    }
    for(;i<area;++i) {
        dst[3*i]=Byte(g[i]+dr[i]); dst[3*i+1]=g[i]; dst[3*i+2]=Byte(g[i]+db[i]);
    }
}
}

namespace zx8 {
void context_avx2(const Byte* above, unsigned width, unsigned plane, Byte* dst) {
    constexpr unsigned thresholds[3][3] = {{6,1,20},{3,0,9},{4,0,10}};
    const auto* t = thresholds[plane];
    auto one = [&](unsigned x) {
        auto mag=[](Byte v){ return std::min(unsigned(v),256u-v); };
        const auto a=x ? mag(above[x-1]) : 0, b=mag(above[x]), c=x+1<width ? mag(above[x+1]) : 0;
        dst[x] = Byte(a+b+c>t[0] ? 2+(a+b+c>t[2]) : (std::max({a,b,c})>t[1]));
    };
    one(0);
    unsigned x=1;
    const auto zero=_mm256_setzero_si256();
    const auto mid=_mm256_set1_epi8(char(t[0])), low=_mm256_set1_epi8(char(t[1]));
    const auto high=_mm256_set1_epi8(char(t[2])), ones=_mm256_set1_epi8(1);
    auto gt=[&](__m256i v,__m256i threshold) {
        return _mm256_andnot_si256(_mm256_cmpeq_epi8(_mm256_subs_epu8(v,threshold),zero),ones);
    };
    for (;x+32<width;x+=32) {
        auto load=[](const Byte* p) {
            return _mm256_abs_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)));
        };
        const auto a=load(above+x-1), b=load(above+x), c=load(above+x+1);
        const auto sum=_mm256_adds_epu8(a,_mm256_adds_epu8(b,c));
        const auto over=gt(sum,mid);
        const auto low_context=gt(_mm256_max_epu8(a,_mm256_max_epu8(b,c)),low);
        const auto large=_mm256_add_epi8(_mm256_set1_epi8(2),gt(sum,high));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst+x),
            _mm256_blendv_epi8(low_context,large,_mm256_sub_epi8(zero,over)));
    }
    for (;x<width;++x) one(x);
}

}

namespace zxw102 {
namespace {

__m256i load_bytes(const Byte* address) {
    return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(address));
}

}
}

namespace zx8 {
void unpack_avx2(const Byte* bits, Byte* pixels, unsigned w, unsigned rows, unsigned channels) {
    const int area=int(w*rows), pitch=(area+7)/8;
    Bytes planes(size_t(area)*3);
    for (unsigned c=0;c<3;++c) channel_back(bits+8*size_t(pitch)*c,planes.data()+size_t(area)*c,w,rows,pitch);
    if (channels==3) { merge_rgb(planes.data(),planes.data()+area,planes.data()+2*area,pixels,area); return; }
    const auto* alpha=bits+size_t(pitch)*24;
    for (int i=0;i<area;++i) {
        const Byte g=planes[i];
        pixels[4*i]=Byte(g+planes[area+i]); pixels[4*i+1]=g; pixels[4*i+2]=Byte(g+planes[2*area+i]);
        pixels[4*i+3]=Byte(alpha[i]+(i>=int(w)?pixels[4*(i-int(w))+3]:0));
    }
}
}


namespace zxw102 {
void rgb_avx2(const uint8_t* g,const uint8_t* dr,const uint8_t* db,uint8_t* dst,unsigned count) {
    const auto bias=_mm256_set1_epi8(-128);
    const auto one=_mm256_set1_epi8(1);
    unsigned x=0;
    for(;x+32<=count;x+=32){
        auto green=load_bytes(g+x);
        auto red=_mm256_add_epi8(green,_mm256_xor_si256(load_bytes(dr+x),bias));
        // PAVGB rounds up. Subtract the low bit when the sum is odd.
        auto avg=_mm256_sub_epi8(_mm256_avg_epu8(red,green),
                                 _mm256_and_si256(_mm256_xor_si256(green,red),one));
        auto blue=_mm256_add_epi8(avg,_mm256_xor_si256(load_bytes(db+x),bias));
        auto store=[](uint8_t* p,__m128i r,__m128i g,__m128i b){
            emit_rgb<0>(p,r,g,b);emit_rgb<1>(p,r,g,b);emit_rgb<2>(p,r,g,b);
        };
        store(dst+x*3,_mm256_castsi256_si128(red),_mm256_castsi256_si128(green),_mm256_castsi256_si128(blue));
        store(dst+x*3+48,_mm256_extracti128_si256(red,1),_mm256_extracti128_si256(green,1),_mm256_extracti128_si256(blue,1));
    }
    for(;x<count;++x){
        const uint8_t r=uint8_t(g[x]+dr[x]-128);
        dst[3*x]=r;dst[3*x+1]=g[x];dst[3*x+2]=uint8_t((r+g[x])/2+db[x]-128);
    }
}
}

namespace zxw102 {
namespace {
template<int group> void transpose_pass(const __m128i* src,__m128i* dst){
    for(unsigned base=0;base<16;base+=2*group){
        for(unsigned j=0;j<group;++j){
            __m128i a=src[base+j],b=src[base+j+group],lo,hi;
            if constexpr(group==1){lo=_mm_unpacklo_epi8(a,b);hi=_mm_unpackhi_epi8(a,b);}
            if constexpr(group==2){lo=_mm_unpacklo_epi16(a,b);hi=_mm_unpackhi_epi16(a,b);}
            if constexpr(group==4){lo=_mm_unpacklo_epi32(a,b);hi=_mm_unpackhi_epi32(a,b);}
            if constexpr(group==8){lo=_mm_unpacklo_epi64(a,b);hi=_mm_unpackhi_epi64(a,b);}
            dst[base+2*j]=lo;dst[base+2*j+1]=hi;
        }
    }
}
void transpose16(__m128i (&v)[16]){
    __m128i tmp[16];
    transpose_pass<1>(v,tmp);transpose_pass<2>(tmp,v);
    transpose_pass<4>(v,tmp);transpose_pass<8>(tmp,v);
}
void med_edge(uint8_t* row,unsigned stride,unsigned begin,unsigned end){
    const auto* north=row-stride;
    for(unsigned x=begin;x<end;++x){
        int left=row[x-1],up=north[x],corner=north[x-1];
        row[x]=uint8_t(row[x]+left+up-std::clamp(corner,std::min(left,up),std::max(left,up)));
    }
}
}
// On diagonal d, left and north are on d-1 and northwest is on d-2.
// Lane j reconstructs column d-j of row y+j. Column zero has no MED step.
void med_rows(uint8_t* band,unsigned stride,unsigned width,unsigned height){
    unsigned y=1;
    for(;width>=32 && y+16<=height;y+=16){
        auto* first=band+size_t(y)*stride;
        const auto* north=first-stride;
        alignas(16) uint8_t l[16],nw[16];
        for(unsigned j=0;j<16;++j){
            auto* row=first+size_t(j)*stride;
            unsigned begin=16-j;
            med_edge(row,stride,1,begin);
            l[j]=row[begin-1];nw[j]=(row-stride)[begin-1];
        }
        auto left=_mm_load_si128((const __m128i*)l);
        auto corner=_mm_load_si128((const __m128i*)nw);
        unsigned d=16;
        for(;d+16<=width;d+=16){
            __m128i v[16];
            for(unsigned j=0;j<16;++j)
                v[j]=_mm_loadu_si128((const __m128i*)(first+size_t(j)*stride+d-j));
            transpose16(v);
            for(unsigned k=0;k<16;++k){
                auto up=_mm_insert_epi8(_mm_slli_si128(left,1),north[d+k],0);
                auto middle=_mm_min_epu8(_mm_max_epu8(left,up),_mm_max_epu8(corner,_mm_min_epu8(left,up)));
                left=_mm_add_epi8(v[k],_mm_sub_epi8(_mm_add_epi8(left,up),middle));
                v[k]=left;corner=up;
            }
            transpose16(v);
            for(unsigned j=0;j<16;++j)
                _mm_storeu_si128((__m128i*)(first+size_t(j)*stride+d-j),v[j]);
        }
        for(unsigned j=0;j<16;++j)med_edge(first+size_t(j)*stride,stride,d-j,width);
    }
    for(;y<height;++y)med_edge(band+size_t(y)*stride,stride,1,width);
}
}

namespace zx16 {
namespace {

inline uint16_t unfold16_tail(Byte lo, Byte hi) noexcept {
    const unsigned f = unsigned(lo) | (unsigned(hi) << 8);
    return static_cast<uint16_t>((f >> 1) ^ (0u - (f & 1u)));
}

inline __m128i merge_load8(const Byte* lo, const Byte* hi) noexcept {
    return _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(lo)),
                             _mm_loadl_epi64(reinterpret_cast<const __m128i*>(hi)));
}

inline __m128i zz_dec_128(__m128i z) noexcept {
    const auto one = _mm_set1_epi16(1);
    const auto zero = _mm_setzero_si128();
    return _mm_xor_si128(_mm_srli_epi16(z, 1), _mm_sub_epi16(zero, _mm_and_si128(z, one)));
}

inline __m256i zz_dec_256(__m256i z) noexcept {
    const auto one = _mm256_set1_epi16(1);
    const auto zero = _mm256_setzero_si256();
    return _mm256_xor_si256(_mm256_srli_epi16(z, 1), _mm256_sub_epi16(zero, _mm256_and_si256(z, one)));
}

inline void interleave_rgb8(__m128i r, __m128i g, __m128i b,
                            __m128i& out0, __m128i& out1, __m128i& out2) noexcept {
    const auto r0 = _mm_setr_epi8(0, 1, -1, -1, -1, -1, 2, 3, -1, -1, -1, -1, 4, 5, -1, -1);
    const auto g0 = _mm_setr_epi8(-1, -1, 0, 1, -1, -1, -1, -1, 2, 3, -1, -1, -1, -1, 4, 5);
    const auto b0 = _mm_setr_epi8(-1, -1, -1, -1, 0, 1, -1, -1, -1, -1, 2, 3, -1, -1, -1, -1);
    const auto r1 = _mm_setr_epi8(-1, -1, 6, 7, -1, -1, -1, -1, 8, 9, -1, -1, -1, -1, 10, 11);
    const auto g1 = _mm_setr_epi8(-1, -1, -1, -1, 6, 7, -1, -1, -1, -1, 8, 9, -1, -1, -1, -1);
    const auto b1 = _mm_setr_epi8(4, 5, -1, -1, -1, -1, 6, 7, -1, -1, -1, -1, 8, 9, -1, -1);
    const auto r2 = _mm_setr_epi8(-1, -1, -1, -1, 12, 13, -1, -1, -1, -1, 14, 15, -1, -1, -1, -1);
    const auto g2 = _mm_setr_epi8(10, 11, -1, -1, -1, -1, 12, 13, -1, -1, -1, -1, 14, 15, -1, -1);
    const auto b2 = _mm_setr_epi8(-1, -1, 10, 11, -1, -1, -1, -1, 12, 13, -1, -1, -1, -1, 14, 15);
    out0 = _mm_or_si128(_mm_or_si128(_mm_shuffle_epi8(r, r0), _mm_shuffle_epi8(g, g0)), _mm_shuffle_epi8(b, b0));
    out1 = _mm_or_si128(_mm_or_si128(_mm_shuffle_epi8(r, r1), _mm_shuffle_epi8(g, g1)), _mm_shuffle_epi8(b, b1));
    out2 = _mm_or_si128(_mm_or_si128(_mm_shuffle_epi8(r, r2), _mm_shuffle_epi8(g, g2)), _mm_shuffle_epi8(b, b2));
}

} // namespace

void from_residuals_avx2(const Byte* residuals, uint16_t* samples,
                         unsigned width, unsigned rows, unsigned channels) {
    const size_t count = size_t(width) * rows;
    if (channels == 1) {
        const Byte* low = residuals;
        const Byte* high = low + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width;
            const uint16_t* prev = y ? cur - width : nullptr;
            const Byte* lo = low + size_t(y) * width;
            const Byte* hi = high + size_t(y) * width;
            unsigned x = 0;
            for (; x + 16 <= width; x += 16) {
                const auto l = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(lo + x)));
                const auto h = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(hi + x)));
                auto d = zz_dec_256(_mm256_or_si256(l, _mm256_slli_epi16(h, 8)));
                if (prev) d = _mm256_add_epi16(d, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(prev + x)));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(cur + x), d);
            }
            for (; x < width; ++x)
                cur[x] = static_cast<uint16_t>((prev ? prev[x] : 0u) + unfold16_tail(lo[x], hi[x]));
        }
        return;
    }
    if (channels == 3) {
        const Byte* lo0 = residuals;             const Byte* hi0 = lo0 + count;
        const Byte* lo1 = residuals + 2 * count; const Byte* hi1 = lo1 + count;
        const Byte* lo2 = residuals + 4 * count; const Byte* hi2 = lo2 + count;
        for (unsigned y = 0; y < rows; ++y) {
            uint16_t* cur = samples + size_t(y) * width * 3;
            const uint16_t* prev = y ? cur - size_t(width) * 3 : nullptr;
            const size_t off = size_t(y) * width;
            unsigned x = 0;
            if (prev) {
                for (; x + 8 <= width; x += 8) {
                    const auto dg = zz_dec_128(merge_load8(lo0 + off + x, hi0 + off + x));
                    const auto dr = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo1 + off + x, hi1 + off + x)));
                    const auto db = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo2 + off + x, hi2 + off + x)));
                    __m128i d0, d1, d2;
                    interleave_rgb8(dr, dg, db, d0, d1, d2);
                    const uint16_t* pp = prev + size_t(x) * 3;
                    uint16_t* cp = cur + size_t(x) * 3;
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp),      _mm_add_epi16(d0, _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp))));
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 8),  _mm_add_epi16(d1, _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp + 8))));
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 16), _mm_add_epi16(d2, _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp + 16))));
                }
                for (; x < width; ++x) {
                    const uint16_t dg = unfold16_tail(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16_tail(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16_tail(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                    cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                    cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                }
            } else {
                for (; x + 8 <= width; x += 8) {
                    const auto dg = zz_dec_128(merge_load8(lo0 + off + x, hi0 + off + x));
                    const auto dr = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo1 + off + x, hi1 + off + x)));
                    const auto db = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo2 + off + x, hi2 + off + x)));
                    __m128i d0, d1, d2;
                    interleave_rgb8(dr, dg, db, d0, d1, d2);
                    uint16_t* cp = cur + size_t(x) * 3;
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp),      d0);
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 8),  d1);
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 16), d2);
                }
                for (; x < width; ++x) {
                    const uint16_t dg = unfold16_tail(lo0[off + x], hi0[off + x]);
                    const uint16_t dr = static_cast<uint16_t>(dg + unfold16_tail(lo1[off + x], hi1[off + x]));
                    const uint16_t db = static_cast<uint16_t>(dg + unfold16_tail(lo2[off + x], hi2[off + x]));
                    const size_t px = size_t(x) * 3;
                    cur[px + 0] = dr;
                    cur[px + 1] = dg;
                    cur[px + 2] = db;
                }
            }
        }
        return;
    }
    const Byte* lo0 = residuals;             const Byte* hi0 = lo0 + count;
    const Byte* lo1 = residuals + 2 * count; const Byte* hi1 = lo1 + count;
    const Byte* lo2 = residuals + 4 * count; const Byte* hi2 = lo2 + count;
    const Byte* lo3 = residuals + 6 * count; const Byte* hi3 = lo3 + count;
    for (unsigned y = 0; y < rows; ++y) {
        uint16_t* cur = samples + size_t(y) * width * 4;
        const uint16_t* prev = y ? cur - size_t(width) * 4 : nullptr;
        const size_t off = size_t(y) * width;
        unsigned x = 0;
        if (prev) {
            for (; x + 8 <= width; x += 8) {
                const auto dg = zz_dec_128(merge_load8(lo0 + off + x, hi0 + off + x));
                const auto dr = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo1 + off + x, hi1 + off + x)));
                const auto db = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo2 + off + x, hi2 + off + x)));
                const auto da = zz_dec_128(merge_load8(lo3 + off + x, hi3 + off + x));
                const auto rg0 = _mm_unpacklo_epi16(dr, dg);
                const auto rg1 = _mm_unpackhi_epi16(dr, dg);
                const auto ba0 = _mm_unpacklo_epi16(db, da);
                const auto ba1 = _mm_unpackhi_epi16(db, da);
                const uint16_t* pp = prev + size_t(x) * 4;
                uint16_t* cp = cur + size_t(x) * 4;
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp),      _mm_add_epi16(_mm_unpacklo_epi32(rg0, ba0), _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp))));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 8),  _mm_add_epi16(_mm_unpackhi_epi32(rg0, ba0), _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp + 8))));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 16), _mm_add_epi16(_mm_unpacklo_epi32(rg1, ba1), _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp + 16))));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 24), _mm_add_epi16(_mm_unpackhi_epi32(rg1, ba1), _mm_loadu_si128(reinterpret_cast<const __m128i*>(pp + 24))));
            }
            for (; x < width; ++x) {
                const uint16_t dg = unfold16_tail(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16_tail(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16_tail(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16_tail(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = static_cast<uint16_t>(prev[px + 0] + dr);
                cur[px + 1] = static_cast<uint16_t>(prev[px + 1] + dg);
                cur[px + 2] = static_cast<uint16_t>(prev[px + 2] + db);
                cur[px + 3] = static_cast<uint16_t>(prev[px + 3] + da);
            }
        } else {
            for (; x + 8 <= width; x += 8) {
                const auto dg = zz_dec_128(merge_load8(lo0 + off + x, hi0 + off + x));
                const auto dr = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo1 + off + x, hi1 + off + x)));
                const auto db = _mm_add_epi16(dg, zz_dec_128(merge_load8(lo2 + off + x, hi2 + off + x)));
                const auto da = zz_dec_128(merge_load8(lo3 + off + x, hi3 + off + x));
                const auto rg0 = _mm_unpacklo_epi16(dr, dg);
                const auto rg1 = _mm_unpackhi_epi16(dr, dg);
                const auto ba0 = _mm_unpacklo_epi16(db, da);
                const auto ba1 = _mm_unpackhi_epi16(db, da);
                uint16_t* cp = cur + size_t(x) * 4;
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp),      _mm_unpacklo_epi32(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 8),  _mm_unpackhi_epi32(rg0, ba0));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 16), _mm_unpacklo_epi32(rg1, ba1));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(cp + 24), _mm_unpackhi_epi32(rg1, ba1));
            }
            for (; x < width; ++x) {
                const uint16_t dg = unfold16_tail(lo0[off + x], hi0[off + x]);
                const uint16_t dr = static_cast<uint16_t>(dg + unfold16_tail(lo1[off + x], hi1[off + x]));
                const uint16_t db = static_cast<uint16_t>(dg + unfold16_tail(lo2[off + x], hi2[off + x]));
                const uint16_t da = unfold16_tail(lo3[off + x], hi3[off + x]);
                const size_t px = size_t(x) * 4;
                cur[px + 0] = dr;
                cur[px + 1] = dg;
                cur[px + 2] = db;
                cur[px + 3] = da;
            }
        }
    }
}

} // namespace zx16
