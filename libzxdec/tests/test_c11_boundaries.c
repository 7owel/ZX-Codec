// SPDX-License-Identifier: Apache-2.0
/* Direct C11 calls. No C++ wrappers, assert() or allocations based on invalid headers. */
#include "zxdec/zxdec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr,"%s:%d: %s (%s)\n",__FILE__,__LINE__,#x,zxdec_last_error()); \
    exit(EXIT_FAILURE); } } while (0)
#define OK(x) CHECK((x) == ZXDEC_OK)
#define SMALL(x) CHECK((x) == ZXDEC_ERR_BUFFER_TOO_SMALL)
static unsigned char input[65536];
static uint16_t pixels[524288], compare[524288];

static size_t load(const char *name) {
    FILE *f = fopen(name, "rb");
    size_t n;
    CHECK(f != NULL);
    n = fread(input, 1, sizeof input, f);
    CHECK(n && feof(f) && !ferror(f));
    CHECK(fclose(f) == 0);
    return n;
}
static void rejected(zxdec_status s) {
    CHECK(s == ZXDEC_ERR_CORRUPT || s == ZXDEC_ERR_UNSUPPORTED);
}
static void invalid(const char *name) {
    size_t n = load(name);
    zxdec_reader *r = NULL;
    zxdec_status s = zxdec_open_memory(input, n, &r);
    if (s == ZXDEC_OK) {
        /* Even a huge declared raster must see the capacity check. A small
           buffer alone never counts as rejection of malformed payload. */
        uint8_t tiny = 0x55;
        SMALL(zxdec_read_image(r, NULL, &tiny, 1, 0, 1));
        CHECK(tiny == 0x55);
        s = zxdec_read_image(r, NULL, pixels, sizeof pixels, 0, 1);
        zxdec_close(r);
    } else CHECK(r == NULL);
    printf("%s rejection=%d\n", name, (int)s);
    rejected(s);
}

typedef struct {
    size_t size, cursor, reads;
    int behavior;
} Stream;
static int read_at(void *ctx, uint64_t off, void *dst, size_t n) {
    Stream *s = (Stream *)ctx;
    ++s->reads;
    CHECK(off <= s->size && n <= s->size - off);
    if (s->behavior == 1) { /* A short host read must signal failure. */
        if (n) memcpy(dst, input + off, n - 1);
        return 1;
    }
    if (s->behavior == 2) return -1;
    if (s->behavior == 3 && off != s->cursor) return 1;
    memcpy(dst, input + off, n);
    s->cursor = (size_t)off + n;
    return 0;
}
static void bad_streams(size_t n) {
    int behavior;
    for (behavior = 1; behavior <= 3; ++behavior) {
        Stream s = {n,0,0,behavior};
        zxdec_reader *r = NULL;
        CHECK(zxdec_open_callbacks(n, read_at, &s, &r) == ZXDEC_ERR_IO);
        CHECK(!r && s.reads >= (behavior == 3 ? 2u : 1u));
    }
}

static void raster(zxdec_reader *r, const zxdec_info *info) {
    const void *icc;
    size_t n;
    zxdec_display_metadata m;
    uint8_t tiny = 0x55;
    OK(zxdec_get_icc(r,&icc,&n));
    CHECK(icc && n == info->icc_size && n > 0);
    OK(zxdec_get_display_metadata(r,&m));
    SMALL(zxdec_read_image(r,NULL,&tiny,1,0,1));
    CHECK(tiny == 0x55);
    OK(zxdec_read_image(r,NULL,pixels,sizeof pixels,0,1));
}
static void layers(zxdec_reader *r) {
    zxdec_layer_info l;
    uint32_t w,h;
    size_t bpp,i,n;
    const void *tree;
    zxdec_rect roi = {3,2,7,5};
    uint8_t tiny = 0x55, part[5*64];
    OK(zxdec_get_edit_tree(r,&tree,&n));
    OK(zxdec_get_layer_info(r,0,&l));
    OK(zxdec_get_level_size(r,0,0,&w,&h));
    CHECK(w >= 10 && h >= 7);
    bpp = l.channels * (l.sample_type == ZXDEC_SAMPLE_U8 ? 1u : 2u);
    CHECK(bpp && bpp <= 8);
    SMALL(zxdec_read_layer(r,0,0,NULL,&tiny,1,0,1));
    CHECK(tiny == 0x55);
    SMALL(zxdec_read_layer(r,0,0,&roi,part,4*64+7*bpp-1,64,1));
    OK(zxdec_read_layer(r,0,0,NULL,pixels,sizeof pixels,0,1));
    memset(part,0x55,sizeof part);
    OK(zxdec_read_layer(r,0,0,&roi,part,sizeof part,64,2));
    for (i=0; i<5; ++i) {
        CHECK(!memcmp(part+i*64,(uint8_t *)pixels+((i+2)*w+3)*bpp,7*bpp));
        CHECK(part[i*64+7*bpp] == 0x55);
    }
}
static void hdr(zxdec_reader *r) {
    const void *attrs;
    size_t n;
    uint8_t tiny = 0x55, a[2][48], b[2][48];
    uint8_t *planes[2][2] = {{a[0],b[0]},{a[1],b[1]}};
    uint32_t ids[2] = {4,0}, i,j;
    size_t sizes[2] = {48,24};
    zxdec_hdr_plane_job jobs[2] = {
        {r,ids,2,1,2,4,3,planes[0],sizes},
        {r,ids,2,5,4,4,3,planes[1],sizes}
    };
    OK(zxdec_get_exr_attributes(r,&attrs,&n));
    CHECK(n && attrs);
    SMALL(zxdec_hdr_read_channels(r,ids,2,NULL,&tiny,1,1));
    CHECK(tiny == 0x55);
    --sizes[1];
    SMALL(zxdec_hdr_read_planes_batch(jobs,2,2));
    ++sizes[1];
    OK(zxdec_hdr_read_planes_batch(jobs,2,2));
    for (i=0;i<2;++i) for (j=0;j<2;++j) {
        zxdec_rect rect = {jobs[i].x,jobs[i].y,4,3};
        zxdec_hdr_channel ch;
        OK(zxdec_hdr_get_channel(r,ids[j],&ch));
        CHECK(ch.type == (uint32_t)(j ? ZXDEC_HDR_HALF : ZXDEC_HDR_FLOAT));
        OK(zxdec_hdr_read_channels(r,ids+j,1,&rect,compare,sizes[j],1));
        CHECK(!memcmp(compare,planes[i][j],sizes[j]));
    }
}
static void raw(zxdec_reader *r) {
    zxdec_raw_info info;
    size_t count,n;
    uint16_t tiny = 0x5555;
    OK(zxdec_raw_get_info(r,&info));
    SMALL(zxdec_raw_read_u16(r,NULL,&tiny,1,1));
    CHECK(tiny == 0x5555);
    n = (size_t)info.width*info.height*info.channels;
    CHECK(n && n <= sizeof pixels/2);
    OK(zxdec_raw_read_u16(r,NULL,pixels,n,1));
    OK(zxdec_raw_get_linearization_table(r,NULL,0,&count));
    CHECK(count == 0);
    memcpy(compare,pixels,n*2);
    OK(zxdec_raw_linearize_u16(r,compare,n));
    CHECK(!memcmp(compare,pixels,n*2));
    CHECK(zxdec_raw_linearize_u16(r,NULL,1) == ZXDEC_ERR_INVALID_ARGUMENT);
    OK(zxdec_raw_linearize_u16(r,NULL,0));
    CHECK(info.has_preview == 0);
    CHECK(zxdec_raw_read_preview_rgb8(r,ZXDEC_RAW_PREVIEW_HALF,(uint8_t *)compare,
                                      sizeof compare,1) == ZXDEC_ERR_UNSUPPORTED);
}
static void volume(zxdec_reader *r, uint32_t kind) {
    zxdec_volume_info info;
    zxdec_volume_roi rois[2] = {{1,3,4,2,3,5},{0,0,0,1,1,1}};
    uint16_t tiny = 0x5555;
    size_t z,y;
    OK(zxdec_volume_get_info(r,&info));
    CHECK(info.kind == kind);
    SMALL(zxdec_volume_read_full(r,&tiny,2,1));
    CHECK(tiny == 0x5555);
    OK(zxdec_volume_read_full(r,pixels,sizeof pixels,1));
    CHECK(zxdec_volume_read_full_typed(r,ZXDEC_SAMPLE_I16,&tiny,1,16) == ZXDEC_ERR_UNSUPPORTED);
    CHECK(zxdec_volume_read_slice_typed(r,ZXDEC_AXIS_XY,0,0,NULL,0,16) == ZXDEC_ERR_UNSUPPORTED);
    CHECK(zxdec_volume_read_rois_typed(r,rois,2,UINT32_MAX,&tiny,1,16) == ZXDEC_ERR_UNSUPPORTED);
    CHECK(tiny == 0x5555);
    OK(zxdec_volume_read_full_typed(r,ZXDEC_SAMPLE_U16,compare,sizeof compare,16));
    CHECK(!memcmp(compare,pixels,2u*info.depth*info.height*info.width));
    OK(zxdec_volume_read_slice(r,ZXDEC_AXIS_XY,1,compare,sizeof compare,1));
    CHECK(!memcmp(compare,pixels+info.height*info.width,2u*info.height*info.width));
    OK(zxdec_volume_read_slice_typed(r,ZXDEC_AXIS_XY,1,ZXDEC_SAMPLE_U16,compare,sizeof compare,16));
    CHECK(!memcmp(compare,pixels+info.height*info.width,2u*info.height*info.width));
    SMALL(zxdec_volume_read_rois(r,rois,2,compare,60,2));
    OK(zxdec_volume_read_rois(r,rois,2,compare,62,2));
    for(z=0;z<2;++z) for(y=0;y<3;++y)
        CHECK(!memcmp(compare+(z*3+y)*5,pixels+((z+1)*info.height+y+3)*info.width+4,10));
    CHECK(compare[30] == pixels[0]);
    memset(compare,0,64);
    OK(zxdec_volume_read_rois_typed(r,rois,2,ZXDEC_SAMPLE_U16,compare,62,16));
    CHECK(!memcmp(compare,pixels+(info.height+3u)*info.width+4u,10u));
    CHECK(compare[30] == pixels[0]);
}

static void put32(uint8_t *p,uint32_t v) {
    unsigned i;
    for(i=0;i<4;++i) p[i]=(uint8_t)(v>>(8*i));
}
/* Append an in-memory classic DNG companion with a four-entry SHORT LUT.
   The strip follows the metadata in the original TIFF address space. */
static void raw_lut(size_t n) {
    static const uint32_t tags[][4] = {
        {256,4,1,128},{257,4,1,96},{258,3,1,14},{262,3,1,32803},
        {273,4,1,142},{279,4,1,21504},{33421,3,2,0x00020002},
        {33422,1,4,0x02010100},{50706,1,4,0x00000401},{50712,3,4,134}
    };
    uint8_t *t = input+n;
    uint16_t lut[4], samples[] = {0,1,2,3,4,16383};
    const uint16_t expected[] = {7,19,207,900,900,900};
    size_t i,count;
    zxdec_reader *r=NULL;
    CHECK(n+142 <= sizeof input);
    memset(t,0,142);
    memcpy(t,"II",2);
    t[2]=42;
    t[4]=8;
    t[8]=10;
    for (i=0;i<10;++i) {
        uint8_t *entry=t+10+12*i;
        put32(entry,tags[i][0]+(tags[i][1]<<16));
        put32(entry+4,tags[i][2]);
        put32(entry+8,tags[i][3]);
    }
    put32(t+134,7u+(19u<<16));
    put32(t+138,207u+(900u<<16));
    OK(zxdec_open_memory(input,n+142,&r));
    SMALL(zxdec_raw_get_linearization_table(r,lut,3,&count));
    CHECK(count==4);
    OK(zxdec_raw_get_linearization_table(r,lut,4,&count));
    CHECK(!memcmp(lut,expected,sizeof lut));
    OK(zxdec_raw_linearize_u16(r,samples,6));
    CHECK(!memcmp(samples,expected,sizeof expected));
    zxdec_close(r);
}
/* Append a self-contained mastering tail to the public silent clip. */
static void pcm(size_t n) {
    uint8_t *tail = input+n;
    uint8_t audio[12] = {0,0x80,0xff,0x7f, 1,2,3,4, 5,6,7,8};
    uint8_t out[8];
    zxdec_reader *r = NULL;
    zxdec_video_pcm_info p;
    zxdec_video_timecode tc;
    char reel[256];
    uint32_t tracks;
    CHECK(n+140 <= sizeof input);
    memset(input+224,0,32);
    memcpy(input+224,"ZXV1MX1",7);
    put32(input+232,(uint32_t)n);
    put32(input+240,140);
    memset(tail,0,140);
    memcpy(tail,"ZXV1MSTR",8);
    put32(tail+8,64);
    put32(tail+16,1);
    put32(tail+64,128);
    put32(tail+72,3);
    memset(tail+80,0xff,8);
    put32(tail+88,48000);
    put32(tail+92,2);
    put32(tail+96,16);
    memcpy(tail+104,"stereo",6);
    memcpy(tail+128,audio,12);
    OK(zxdec_open_memory(input,n+140,&r));
    OK(zxdec_video_get_mastering(r,&tc,reel,&tracks));
    CHECK(tracks == 1);
    OK(zxdec_video_get_pcm_info(r,0,&p));
    CHECK(p.samples == 3 && p.rate == 48000 && p.channels == 2 && p.bits == 16);
    CHECK(p.start_sample == -1 && !strcmp(p.layout,"stereo"));
    SMALL(zxdec_video_read_pcm(r,0,1,2,out,7));
    OK(zxdec_video_read_pcm(r,0,1,2,out,8));
    CHECK(!memcmp(out,audio+4,8));
    CHECK(zxdec_video_read_pcm(r,0,2,2,out,8) == ZXDEC_ERR_INVALID_ARGUMENT);
    CHECK(zxdec_video_get_pcm_info(r,1,&p) == ZXDEC_ERR_NOT_FOUND);
    zxdec_close(r);
}
/* ZIF1 method 0, verbatim planes. Independent geometry and byte oracle. */
static void packet(zxdec_video_info v, const char *fmt, uint32_t w, uint32_t h,
                   uint8_t depth, uint8_t channels, uint32_t chroma) {
    uint8_t data[8192] = {'Z','I','F','1',0,0,0,0};
    size_t offset = 8u+5u*channels, expected = 0, actual, i;
    v.width=w;
    v.height=h;
    memset(v.pix_fmt,0,sizeof v.pix_fmt);
    memset(v.alpha_mode,0,sizeof v.alpha_mode);
    memcpy(v.pix_fmt,fmt,strlen(fmt));
    memcpy(v.alpha_mode,channels==4?"straight":"none",channels==4?8u:4u);
    data[4]=channels;
    data[5]=depth;
    for (i=0;i<channels;++i) {
        uint32_t len = ((i==1 || i==2) ? chroma : w*h)*(depth==8?1u:2u);
        put32(data+9+5*i,len);
        expected+=len;
    }
    CHECK(offset+expected <= sizeof data);
    for (i=0;i<expected;++i)
        data[offset+i] = (depth>8 && (i&1)) ? 1 : (uint8_t)(17*i+3);
    OK(zxdec_video_frame_size(&v,&actual));
    CHECK(actual == expected);
    SMALL(zxdec_video_decode_packet(&v,data,offset+expected,compare,1,1));
    OK(zxdec_video_decode_packet(&v,data,offset+expected,compare,expected,2));
    CHECK(!memcmp(compare,data+offset,expected));
}
static uint64_t little64(const uint8_t *p) {
    uint64_t v = 0;
    unsigned i;
    for (i=0;i<8;++i) v |= (uint64_t)p[i] << (8*i);
    return v;
}
static void video(zxdec_reader *r,size_t n) {
    uint64_t count;
    zxdec_video_info v;
    zxdec_video_time time;
    zxdec_video_batch *batch = NULL;
    zxdec_video_batch_item items[2] = {{r,1},{r,0}};
    size_t bytes;
    uint8_t tiny=0x55;
    OK(zxdec_video_get_info(r,&v,&count));
    OK(zxdec_video_get_frame_time(r,0,&time));
    OK(zxdec_video_frame_size(&v,&bytes));
    CHECK(count >= 2 && bytes <= sizeof pixels/2 - 16);
    SMALL(zxdec_video_read_frame(r,0,&tiny,1,1));
    CHECK(tiny == 0x55);
    OK(zxdec_video_batch_create(2,&batch));
    SMALL(zxdec_video_batch_read(batch,items,2,pixels,2*bytes-1,bytes));
    OK(zxdec_video_batch_read(batch,items,2,pixels,2*bytes+16,bytes+16));
    OK(zxdec_video_read_frame(r,1,compare,bytes,1));
    CHECK(!memcmp(pixels,compare,bytes));
    OK(zxdec_video_read_frame(r,0,compare,bytes,1));
    CHECK(!memcmp((uint8_t *)pixels+bytes+16,compare,bytes));
    {
        uint64_t start = little64(input+256), length = little64(input+264);
        CHECK(start<n && length<=n-start);
        OK(zxdec_video_decode_packet(&v,input+(size_t)start,(size_t)length,pixels,bytes,1));
    }
    CHECK(!memcmp(pixels,compare,bytes));
    items[0].frame_index=count;
    CHECK(zxdec_video_batch_read(batch,items,2,pixels,sizeof pixels,bytes)==ZXDEC_ERR_INVALID_ARGUMENT);
    zxdec_video_batch_destroy(batch);
    packet(v,"gbrp",17,9,8,3,17*9);
    packet(v,"yuv420p10le",15,7,10,3,8*4);
    packet(v,"gbrap12le",1,1,12,4,1);
    packet(v,"gbrap16le",32,13,16,4,32*13);
}

static void one(const char *name,zxdec_format fmt,size_t width_offset,uint32_t kind) {
    zxdec_reader *r=NULL;
    zxdec_info info;
    size_t n=load(name);
    Stream stream={n,0,0,0};
    printf("testing %s\n",name);
    CHECK(n>width_offset+4 && zxdec_probe_bytes(input,n)==fmt);
    rejected(zxdec_open_memory(input,10,&r));
    CHECK(!r);
    if (fmt==ZXDEC_FORMAT_ZXI) bad_streams(n);
    OK(zxdec_open_callbacks(n,read_at,&stream,&r));
    CHECK(zxdec_get_format(r)==fmt);
    OK(zxdec_get_info(r,&info));
    CHECK(info.format==fmt);
    switch(fmt) {
    case ZXDEC_FORMAT_ZXI: raster(r,&info); break;
    case ZXDEC_FORMAT_ZXIL: layers(r); break;
    case ZXDEC_FORMAT_ZXF: hdr(r); break;
    case ZXDEC_FORMAT_ZXV1: CHECK(n>=288); video(r,n); break;
    case ZXDEC_FORMAT_ZXRAW: raw(r); break;
    case ZXDEC_FORMAT_ZXV3D: volume(r,kind); break;
    default: CHECK(0);
    }
    CHECK(stream.reads>1);
    zxdec_close(r);
    r=NULL;
    if (fmt==ZXDEC_FORMAT_ZXI) {
        /* Payload is unchanged. Capacity must be checked before stripe decode. */
        uint8_t tiny=0x55;
        put32(input+width_offset,65537);
        OK(zxdec_open_memory(input,n,&r));
        OK(zxdec_get_info(r,&info));
        CHECK(info.width==65537);
        SMALL(zxdec_read_image(r,NULL,&tiny,1,0,1));
        CHECK(tiny==0x55);
        zxdec_close(r);
        r=NULL;
    }
    if (fmt==ZXDEC_FORMAT_ZXRAW) raw_lut(n);
    if (fmt==ZXDEC_FORMAT_ZXV1) {
        pcm(n);
        n=load(name);
    }
    memset(input+width_offset,0,4);
    rejected(zxdec_open_memory(input,n,&r));
    CHECK(!r);
}

int main(int argc,char **argv) {
    if(argc==2) {
        invalid(argv[1]);
        return 0;
    }
    CHECK(argc==1);
    {
        zxdec_reader *file=NULL;
        OK(zxdec_open_file("sample.zxv1",&file));
        OK(zxdec_video_read_frame(file,0,pixels,sizeof pixels,1));
        zxdec_close(file);
    }
    one("sample.zxi",ZXDEC_FORMAT_ZXI,8,0);
    one("sample.zxil",ZXDEC_FORMAT_ZXIL,16,0);
    one("sample.zxf",ZXDEC_FORMAT_ZXF,8,0);
    one("sample.zxv1",ZXDEC_FORMAT_ZXV1,16,0);
    one("sample.zxraw",ZXDEC_FORMAT_ZXRAW,8,0);
    one("sample.zxv3d",ZXDEC_FORMAT_ZXV3D,16,ZXDEC_VOL_KIND_B48);
    one("sample_b48root.zxv3d",ZXDEC_FORMAT_ZXV3D,16,ZXDEC_VOL_KIND_B48ROOT);
    return 0;
}
