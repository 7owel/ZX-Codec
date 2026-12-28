// SPDX-License-Identifier: Apache-2.0
#include "zxdec/zxdec.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #x, zxdec_last_error()); return 1; } } while (0)

namespace {
using Bytes = std::vector<uint8_t>;
using Words = std::vector<uint16_t>;
void put(uint8_t* p, unsigned v, unsigned n=4) {
    for (unsigned j=0; j<n; ++j) p[j]=uint8_t(v>>(8*j));
}

struct Source {
    Bytes data;
    size_t calls=0, bytes=0;
    uint64_t fail_at=UINT64_MAX;
    void reset() { calls=bytes=0; }
    static int read(void* ctx, uint64_t at, void* dst, size_t n) {
        auto& src=*static_cast<Source*>(ctx);
        if (at>src.data.size() || n>src.data.size()-at) return 1;
        ++src.calls;
        if (at<=src.fail_at && src.fail_at-at<n) return 1;
        src.bytes+=n;
        std::memcpy(dst,src.data.data()+at,n);
        return 0;
    }
};

// Uncompressed ZT tables inside public mode 5, with distinct per-phase ADC maps.
Bytes synthetic(bool bayer) {
    constexpr unsigned count=64, n=128*64, packet=4+2*n, start=80+28+4*count;
    Bytes data(start+count*packet);
    auto* h=data.data();
    std::memcpy(h,"ZXRW",4);
    put(h+4,3,2); put(h+6,80,2); put(h+8,128); put(h+12,64*count);
    h[16]=1; h[17]=16; h[18]=uint8_t(bayer); h[21]=1; h[22]=1; h[23]=2;
    put(h+24,64,2); put(h+28,count); put(h+32,28); put(h+52,count*packet);
    put(h+72,65535);
    for (unsigned i=0; i<4; ++i) put(h+80+7*i,3+113*i,2);
    for (unsigned i=0; i<count; ++i) {
        put(h+108+4*i,packet);
        auto* p=h+start+packet*i;
        p[0]=5; p[1]='Z'; p[2]='T';
        for (unsigned j=0; j<n; ++j) p[4+j]=uint8_t(2*((j+i)%31));
    }
    return data;
}

// Classic TIFF companion with a non-identity SHORT linearization table.
void add_lut(Bytes& data) {
    constexpr unsigned len=16384, extent=134+2*len;
    const unsigned tags[][4] = {
        {256,4,1,128},{257,4,1,96},{258,3,1,14},{262,3,1,32803},
        {273,4,1,extent},{279,4,1,21504},{33421,3,2,0x00020002},
        {33422,1,4,0x02010100},{50706,1,4,0x00000401},{50712,3,len,134}
    };
    const size_t start=data.size();
    data.resize(start+extent);
    auto* t=data.data()+start;
    t[0]='I'; t[1]='I'; t[2]=42; t[4]=8; t[8]=10;
    for (unsigned i=0; i<10; ++i) {
        auto* e=t+10+12*i;
        put(e,tags[i][0]+(tags[i][1]<<16)); put(e+4,tags[i][2]); put(e+8,tags[i][3]);
    }
    for (unsigned i=0; i<len; ++i) put(t+134+2*i,3*i+7,2);
}

int verify(Source& src, bool lut) {
    zxdec_reader* r=nullptr;
    CHECK(zxdec_open_callbacks(src.data.size(), Source::read, &src, &r)==ZXDEC_OK);
    zxdec_raw_info info{};
    CHECK(zxdec_raw_get_info(r,&info)==ZXDEC_OK);
    size_t count=0;
    CHECK(zxdec_raw_get_linearization_table(r,nullptr,0,&count)==ZXDEC_OK);
    CHECK(count==(lut ? 16384u : 0u));
    Words full(size_t(info.width)*info.height);
    src.reset();
    CHECK(zxdec_raw_read_u16(r,nullptr,full.data(),full.size(),4)==ZXDEC_OK);
    const size_t full_bytes=src.bytes;
    const zxdec_rect cases[]={{3,2,7,5},{0,0,1,1},{127,info.height-1,1,1},
        {2,3,17,13},{1,1,33,64},{8,62,19,8},{1,64,127,31},{0,0,128,info.height},
        {5,3,51,info.height-4}};
    for (const auto& q : cases) {
        const size_t n=size_t(q.width)*q.height, tight=q.width*2, stride=tight+5;
        const size_t need=(q.height-1)*stride+tight;
        Bytes padded(need+2,0xba);
        Words roi(n+1,0xaaaa);
        src.reset();
        CHECK(zxdec_raw_read_u16(r,&q,roi.data(),n-1,2)==ZXDEC_ERR_BUFFER_TOO_SMALL);
        CHECK(zxdec_read_image(r,&q,padded.data()+1,need-1,stride,2)==ZXDEC_ERR_BUFFER_TOO_SMALL);
        CHECK(zxdec_read_image(r,&q,padded.data()+1,need,tight-1,2)==ZXDEC_ERR_INVALID_ARGUMENT);
        CHECK(!src.calls && roi[0]==0xaaaa && padded[1]==0xba);
        CHECK(zxdec_raw_read_u16(r,&q,roi.data(),n,3)==ZXDEC_OK && roi.back()==0xaaaa);
        if (q.width<128) CHECK(src.calls==(q.y+q.height-1)/64-q.y/64+1);
        if (q.width==7) {
            std::printf("bayer=%u height=%u lut=%zu full=%zu crop=%zu requests=%zu\n",
                        info.is_bayer,info.height,count,full_bytes,src.bytes,src.calls);
            CHECK(src.bytes < full_bytes && (info.height==96 || src.bytes*60<full_bytes));
        }
        CHECK(zxdec_read_image(r,&q,padded.data()+1,need,stride,3)==ZXDEC_OK);
        CHECK(padded.front()==0xba && padded.back()==0xba);
        for (size_t y=0; y<q.height; ++y) {
            const auto* ref=full.data()+(y+q.y)*info.width+q.x;
            CHECK(!std::memcmp(roi.data()+y*q.width,ref,tight));
            CHECK(!std::memcmp(padded.data()+1+y*stride,ref,tight));
            if (y+1<q.height) for (size_t x=tight; x<stride; ++x) CHECK(padded[1+y*stride+x]==0xba);
        }
        CHECK(zxdec_raw_linearize_u16(r,roi.data(),n)==ZXDEC_OK);
        for (size_t i=0; i<n; ++i) {
            const auto v=full[(i/q.width+q.y)*info.width+q.x+i%q.width];
            CHECK(roi[i]==(lut ? v*3+7 : v));
        }
    }
    const zxdec_rect bad[]={{0,0,0,1},{127,0,2,1},{0,info.height,1,1},{UINT32_MAX,1,5,1}};
    src.reset();
    for (const auto& q : bad)
        CHECK(zxdec_raw_read_u16(r,&q,full.data(),full.size(),2)==ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(zxdec_read_image(r,cases,full.data(),full.size()*2,SIZE_MAX,1)==ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(!src.calls);
    zxdec_close(r);
    return 0;
}
}

int main(int argc, char**) {
    Source src;
    std::ifstream f("sample.zxraw",std::ios::binary);
    src.data.assign(std::istreambuf_iterator<char>(f),{});
    if (argc==1) CHECK(!verify(src,false));
    const auto meta=src.data.size();
    add_lut(src.data);
    if (argc>1) {
        for (auto at : {meta,meta+8,meta+134}) {
            // Header, TIFF directory, then the non-identity table itself.
            src.fail_at=at;
            zxdec_reader* r=nullptr;
            CHECK(zxdec_open_callbacks(src.data.size(),Source::read,&src,&r)==ZXDEC_ERR_IO);
            CHECK(!r && *zxdec_last_error());
        }
        src.fail_at=UINT64_MAX;
        CHECK(!verify(src,true));
        // Invalid optional metadata still permits reading sensor codes.
        src.data[meta]=0;
        return verify(src,false);
    }
    CHECK(!verify(src,true));
    for (bool bayer : {true,false}) {
        src.data=synthetic(bayer);
        CHECK(!verify(src,false));
    }
    // A bad second mode must not leave even the first row in either output.
    struct BadMode { uint8_t version, mode; bool bayer; zxdec_status status; };
    const BadMode bad_modes[] = {
        {3,14,true,ZXDEC_ERR_CORRUPT}, {1,10,true,ZXDEC_ERR_CORRUPT},
        {1,11,true,ZXDEC_ERR_CORRUPT}, {3,13,true,ZXDEC_ERR_CORRUPT},
        {3,6,false,ZXDEC_ERR_CORRUPT}, {3,9,true,ZXDEC_ERR_UNSUPPORTED}
    };
    for (auto bad : bad_modes) {
        src.data = synthetic(bad.bayer);
        src.data[4] = bad.version;
        src.data[108 + 4*64 + (4 + 2*128*64)] = bad.mode;
        zxdec_reader* r = nullptr;
        CHECK(zxdec_open_callbacks(src.data.size(),Source::read,&src,&r)==ZXDEC_OK);
        const zxdec_rect full{0,0,128,64*64}, first{0,0,1,1}, second{0,64,1,1};
        Words dst(full.width*full.height,0xabab);
        Bytes padded(257*full.height,0xcd);
        CHECK(zxdec_raw_read_u16(r,nullptr,dst.data(),dst.size(),1)==bad.status);
        CHECK(std::all_of(dst.begin(),dst.end(),[](auto v){return v==0xabab;}));
        CHECK(zxdec_read_image(r,&full,padded.data(),padded.size(),257,4)==bad.status);
        CHECK(std::all_of(padded.begin(),padded.end(),[](auto v){return v==0xcd;}));
        src.reset();
        CHECK(zxdec_raw_read_u16(r,&first,dst.data(),1,1)==ZXDEC_OK && src.calls==1);
        CHECK(zxdec_raw_read_u16(r,&second,dst.data(),1,1)==bad.status && src.calls==2);
        zxdec_close(r);
    }
    // The crop path still rejects non-public modes in a requested strip.
    for (uint8_t mode : std::vector<uint8_t>{0,9,12}) {
        src.data[108+4*64]=mode;
        zxdec_reader* r=nullptr;
        CHECK(zxdec_open_callbacks(src.data.size(), Source::read, &src, &r)==ZXDEC_OK);
        uint16_t dst=0;
        const zxdec_rect q{1,1,1,1};
        CHECK(zxdec_raw_read_u16(r,&q,&dst,1,1)==ZXDEC_ERR_UNSUPPORTED);
        zxdec_close(r);
    }
    return 0;
}
