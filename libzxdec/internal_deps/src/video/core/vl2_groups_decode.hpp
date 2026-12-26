// SPDX-License-Identifier: Apache-2.0
namespace groups {
class Cursor {
protected:
    const Byte* base_{};
    const Byte* cursor_{};
    const Byte* end_{};
    size_t zeroes_{};

private:
    template<bool store_values>
    void read(size_t remaining,uint16_t* values) {
        while (remaining) {
            if (zeroes_) {
                const size_t count=std::min(zeroes_,remaining);
                zeroes_-=count;
                remaining-=count;
                if constexpr (store_values) values+=count;
                continue;
            }
            if (cursor_==end_) fail("short ZVL2 coefficient stream");
            const unsigned token=*cursor_++;
            if (token&0x80) {
                zeroes_=(token&0x7f)+1;
                continue;
            }
            unsigned value=token;
            if (!token) fail("invalid ZVL2 coefficient token");
            if (token==0x7f) {
                if (end_-cursor_<2) fail("short ZVL2 coefficient escape");
                value=unsigned(cursor_[0]) | (unsigned(cursor_[1])<<8);
                cursor_+=2;
                if (value<127) fail("invalid ZVL2 coefficient escape");
            }
            if constexpr (store_values) *values++=uint16_t(value);
            --remaining;
        }
    }

public:
    const Byte* base() const { return base_; }

    void skip_groups(size_t count) { read<false>(count*coefficients,nullptr); }

    simde__m256i next() {
        if (zeroes_>=lanes) {
            zeroes_-=lanes;
            return simde_mm256_setzero_si256();
        }
        alignas(32) uint16_t words[lanes]{};
        read<true>(lanes,words);
        return simde_mm256_load_si256(reinterpret_cast<const simde__m256i*>(words));
    }

    void finish() const {
        if (zeroes_ || cursor_!=end_) fail("trailing ZVL2 coefficients");
    }
};

class Reader : public Cursor {
public:
    using CursorType=Cursor;

    void open(size_t count,const Byte* src,size_t size,size_t plain,ZSTD_DCtx* ctx,Workspace& scratch) {
        if (size<header || get32(src+1)!=plain || get32(src+5)!=size-header ||
            plain<=prefix_size(count) || plain>maximum(count))
            fail("invalid ZVL2 coefficient size");
        const size_t stored=size-header;
        const Byte* data=src+header;
        switch (src[0]) {
        case 0:
            if (stored!=plain) fail("invalid ZVL2 stored coefficients");
            base_=data;
            break;
        case 1: {
            if (!stored || ZSTD_getFrameContentSize(data,stored)!=plain ||
                checked_zstd(ZSTD_findFrameCompressedSize(data,stored))!=stored)
                fail("invalid ZVL2 compressed coefficients");
            auto* buffer=scratch.reserve(plain);
            if (checked_zstd(ZSTD_decompressDCtx(ctx,buffer,plain,data,stored))!=plain)
                fail("invalid ZVL2 compressed coefficients");
            base_=buffer;
            break;
        }
        default:
            fail("invalid ZVL2 coefficient method");
        }
        cursor_=base_+prefix_size(count);
        end_=base_+plain;
        zeroes_=0;
    }
};
} // namespace groups
