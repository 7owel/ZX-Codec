/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright (c) 2026-2027 Zhenxiang (Wuxi) Technology Co., Ltd. */
#include "zx_zxi_ref.h"
#include <stdlib.h>
#include <string.h>

#define RANS_BASE (UINT32_C(1) << 23)
#define STRIPE_LIMIT (UINT32_C(1) << 30)

typedef zx_zxi_ref_status Status;
typedef struct {
    const uint8_t *p;
    size_t left;
} Reader;

static const uint8_t *take(Reader *r, size_t n)
{
    const uint8_t *p = r->p;
    if (n > r->left)
        return NULL;
    r->p += n;
    r->left -= n;
    return p;
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((unsigned)p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | ((uint32_t)le16(p + 2) << 16);
}

static uint64_t le64(const uint8_t *p)
{
    return le32(p) | ((uint64_t)le32(p + 4) << 32);
}

static int multiply(size_t a, size_t b, size_t *out)
{
    if (b && a > SIZE_MAX / b)
        return 0;
    *out = a * b;
    return 1;
}

static uint32_t smaller(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}

static uint32_t blocks(uint32_t n, uint32_t step)
{
    return 1 + (n - 1) / step;
}

static unsigned pixel_bytes(const zx_zxi_ref_info *i)
{
    return i->channels * (i->depth == 8 ? 1u : 2u);
}

typedef struct {
    zx_zxi_ref_info info;
    uint32_t across, count, block_width;
    unsigned entry_size;
    const uint8_t *table;
    Reader payload;
} Layout;

static Status read_layout(Reader r, Layout *layout)
{
    zx_zxi_ref_info *i = &layout->info;
    uint32_t k;
    const uint8_t *p;
    size_t table_bytes;
    Reader check;
    memset(layout, 0, sizeof(*layout));
    if (r.left >= 8 && memcmp(r.p, "ZXI27S\r\n", 8) == 0) {
        p = take(&r, 32);
        if (!p)
            return ZX_ZXI_REF_ERR_INVALID;
        i->width = le32(p + 8);
        i->height = le32(p + 12);
        i->stripe_rows = le32(p + 16);
        i->icc_offset = 32;
        i->icc_size = le32(p + 20);
        i->channels = p[24];
        i->depth = p[25];
        i->alpha = p[26];
        i->family = p[27];
        if (le32(p + 28) || (i->channels != 3 && i->channels != 4) ||
            i->alpha > 2 || (i->channels == 3 && i->alpha) ||
            (i->depth != 8 && i->depth != 10 && i->depth != 16))
            return ZX_ZXI_REF_ERR_INVALID;
        if (i->family != 0 && !(i->family == 3 && i->depth == 8) &&
            !(i->family == 2 && i->depth == 16))
            return ZX_ZXI_REF_ERR_UNSUPPORTED;
        layout->entry_size = 8;
        layout->block_width = i->width;
    } else if (r.left >= 4 && memcmp(r.p, "ZXTI", 4) == 0) {
        p = take(&r, 24);
        if (!p)
            return ZX_ZXI_REF_ERR_INVALID;
        if (memcmp(p + 12, "\x08\x01\x01\0\0\0\0\0", 8) != 0)
            return ZX_ZXI_REF_ERR_UNSUPPORTED;
        i->is_zxti = 1;
        i->width = le32(p + 4);
        i->height = le32(p + 8);
        i->icc_size = le32(p + 20);
        i->icc_offset = 24;
        i->channels = 3;
        i->depth = 8;
        i->family = 3;
        i->stripe_rows = smaller(i->height, 512);
        layout->block_width = smaller(i->width, 512);
        layout->entry_size = 4;
    } else {
        return ZX_ZXI_REF_ERR_INVALID;
    }
    if (!i->width || !i->height || i->width > 300000 || i->height > 300000 ||
        !i->stripe_rows || i->stripe_rows > i->height || !take(&r, i->icc_size))
        return ZX_ZXI_REF_ERR_INVALID;
    if ((uint64_t)layout->block_width * i->stripe_rows * pixel_bytes(i) > STRIPE_LIMIT)
        return ZX_ZXI_REF_ERR_INVALID;
    layout->across = blocks(i->width, layout->block_width);
    i->stripe_count = blocks(i->height, i->stripe_rows);
    /* At most 586 x 586 tiles, or 300000 full-width stripes. */
    layout->count = layout->across * i->stripe_count;
    if (i->is_zxti) {
        p = take(&r, 12);
        if (!p || le32(p) != layout->block_width ||
            le32(p + 4) != i->stripe_rows || le32(p + 8) != layout->count)
            return ZX_ZXI_REF_ERR_INVALID;
    }
    if (!multiply(layout->count, layout->entry_size, &table_bytes))
        return ZX_ZXI_REF_ERR_INVALID;
    layout->table = take(&r, table_bytes);
    if (!layout->table)
        return ZX_ZXI_REF_ERR_INVALID;
    layout->payload = r;
    check = r;
    p = layout->table;
    for (k = 0; k < layout->count; ++k, p += layout->entry_size) {
        uint64_t n = i->is_zxti ? le32(p) : le64(p);
        if (!n || n > check.left || !take(&check, (size_t)n))
            return ZX_ZXI_REF_ERR_INVALID;
    }
    return check.left ? ZX_ZXI_REF_ERR_INVALID : ZX_ZXI_REF_OK;
}

zx_zxi_ref_status zx_zxi_ref_probe(const uint8_t *data, size_t size,
                                   zx_zxi_ref_info *out_info)
{
    Layout layout;
    Reader r = {data, size};
    Status st;
    if (!data || !out_info)
        return ZX_ZXI_REF_ERR_ARGUMENT;
    st = read_layout(r, &layout);
    if (st == ZX_ZXI_REF_OK)
        *out_info = layout.info;
    return st;
}

typedef struct {
    uint16_t start[256], freq[256];
    uint8_t symbol[4096];
} Model;

static int add_symbol(Model *m, unsigned sym, unsigned freq, unsigned *sum)
{
    if (freq > 4096u - *sum)
        return 0;
    m->start[sym] = (uint16_t)*sum;
    m->freq[sym] = (uint16_t)freq;
    if (freq) {
        memset(m->symbol + *sum, (int)sym, freq);
        *sum += freq;
    }
    return 1;
}

static int read_states(Reader *r, uint32_t states[4])
{
    unsigned j;
    const uint8_t *p = take(r, 16);
    if (!p)
        return 0;
    for (j = 0; j < 4; ++j) {
        states[j] = le32(p + 4*j);
        if (states[j] < RANS_BASE || states[j] >= (UINT32_C(1) << 31))
            return 0;
    }
    return 1;
}

static int read_symbol(Reader *r, uint32_t *state, const Model *m, uint8_t *out)
{
    uint32_t x = *state;
    unsigned slot = x & 4095, sym = m->symbol[slot];
    x = m->freq[sym] * (x >> 12) + slot - m->start[sym];
    while (x < RANS_BASE) {
        const uint8_t *p = take(r, 1);
        if (!p)
            return 0;
        x = (x << 8) | *p;
    }
    *state = x;
    *out = (uint8_t)sym;
    return 1;
}

static int finished(const Reader *r, const uint32_t states[4])
{
    return !r->left && states[0] == RANS_BASE && states[1] == RANS_BASE &&
           states[2] == RANS_BASE && states[3] == RANS_BASE;
}

static int read_plane(Reader *r, uint8_t *dst, size_t count)
{
    Model model;
    Reader body;
    uint32_t states[4], n;
    unsigned j, used, sum = 0;
    int previous = -1;
    size_t k;
    const uint8_t *p = take(r, 4);
    if (!p)
        return 0;
    n = le32(p);
    if (!n) {
        p = take(r, count);
        if (p)
            memcpy(dst, p, count);
        return p != NULL;
    }
    if (n >= count || !(body.p = take(r, n)))
        return 0;
    body.left = n;
    if (n == 1) {
        memset(dst, *body.p, count);
        return 1;
    }
    used = (unsigned)*take(&body, 1) + 1;
    if (used < 2)
        return 0;
    for (j = 0; j < used; ++j) {
        p = take(&body, 3);
        if (!p || (int)p[0] <= previous || !le16(p + 1) ||
            !add_symbol(&model, p[0], le16(p + 1), &sum))
            return 0;
        previous = p[0];
    }
    if (sum != 4096 || !read_states(&body, states))
        return 0;
    for (k = 0; k < count; ++k)
        if (!read_symbol(&body, &states[k & 3], &model, &dst[k]))
            return 0;
    return finished(&body, states);
}

static unsigned unpack(const uint8_t *p, unsigned bytes)
{
    return bytes == 1 ? *p : le16(p);
}

static void pack(uint8_t *p, unsigned bytes, unsigned v)
{
    *p = (uint8_t)v;
    if (bytes == 2)
        p[1] = (uint8_t)(v >> 8);
}

/* Unsigned arithmetic gives modular reconstruction at every precision. */
static unsigned unfold(unsigned z)
{
    return (z >> 1) ^ (0u - (z & 1u));
}

static unsigned med(unsigned left, unsigned top, unsigned corner)
{
    unsigned low = smaller(left, top), high = left + top - low;
    if (corner <= low)
        return high;
    if (corner >= high)
        return low;
    return left + top - corner;
}

static Status high_depth(Reader r, uint8_t *dst, uint32_t w, uint32_t h,
                         unsigned channels, unsigned depth)
{
    static const uint8_t components[] = {1, 0, 2, 3};
    const unsigned bytes = depth == 8 ? 1 : 2, step = channels * bytes;
    const unsigned mask = (1u << depth) - 1;
    const size_t count = (size_t)w * h, total = count * step, row = (size_t)w * step;
    size_t k;
    unsigned c;
    uint8_t *planes;
    const uint8_t *tag = take(&r, 1);
    Status st = ZX_ZXI_REF_ERR_INVALID;
    if (!tag)
        return st;
    if (*tag == 0) {
        if (r.left != total)
            return st;
        if (depth == 10)
            for (k = 0; k < total; k += 2)
                if (le16(r.p + k) > mask)
                    return st;
        memcpy(dst, r.p, total);
        return ZX_ZXI_REF_OK;
    }
    if (*tag != 1)
        return st;
    planes = (uint8_t *)malloc(count * bytes);
    if (!planes)
        return ZX_ZXI_REF_ERR_NOMEM;
    for (c = 0; c < channels; ++c) {
        uint8_t *out = dst + components[c] * bytes;
        if (!read_plane(&r, planes, count) ||
            (bytes == 2 && !read_plane(&r, planes + count, count)))
            goto done;
        for (k = 0; k < count; ++k) {
            uint8_t *p = out + k * step;
            unsigned z = planes[k], top = k >= w ? unpack(p - row, bytes) : 0;
            unsigned prediction = top;
            if (k % w) {
                unsigned corner = k >= w ? unpack(p - row - step, bytes) : 0;
                prediction = med(unpack(p - step, bytes), top, corner);
            }
            if (bytes == 2)
                z |= (unsigned)planes[count + k] << 8;
            if (z > mask)
                goto done;
            pack(p, bytes, (prediction + unfold(z)) & mask);
        }
    }
    if (r.left)
        goto done;
    for (k = 0; k < count; ++k) {
        uint8_t *p = dst + k * step;
        unsigned base = unpack(p + bytes, bytes) - (1u << (depth - 1));
        pack(p, bytes, (unpack(p, bytes) + base) & mask);
        pack(p + 2 * bytes, bytes, (unpack(p + 2 * bytes, bytes) + base) & mask);
    }
    st = ZX_ZXI_REF_OK;
done:
    free(planes);
    return st;
}

static Status inflate_frame(const zx_zxi_ref_decode_opts *opts, Reader frame,
                            uint8_t *dst, size_t expected)
{
    size_t written = 0;
    if (!opts || !opts->zstd)
        return ZX_ZXI_REF_ERR_NEEDS_ZSTD;
    if (!frame.left || opts->zstd(opts->opaque, frame.p, frame.left, dst,
                                  expected, &written) != 0 || written != expected)
        return ZX_ZXI_REF_ERR_INVALID;
    return ZX_ZXI_REF_OK;
}

static unsigned magnitude(uint8_t v)
{
    return smaller(v, 256u - v);
}

static unsigned tile_context(const uint8_t *above, unsigned x, unsigned w,
                             unsigned plane)
{
    static const uint8_t threshold[3][3] = {{6,1,20}, {3,0,9}, {4,0,10}};
    const uint8_t *t = threshold[plane];
    unsigned l = x ? magnitude(above[x-1]) : 0;
    unsigned n = magnitude(above[x]);
    unsigned r = x + 1 < w ? magnitude(above[x+1]) : 0;
    unsigned sum = l + n + r;
    if (sum > t[0])
        return 2u + (sum > t[2]);
    return l > t[1] || n > t[1] || r > t[1];
}

static Status tile_tables(Reader *r, const zx_zxi_ref_decode_opts *opts, Model *models)
{
    uint8_t inflated[6144];
    const uint8_t *header = take(r, 5), *raw;
    uint32_t length;
    unsigned j;
    if (!header)
        return ZX_ZXI_REF_ERR_INVALID;
    length = le32(header + 1);
    raw = take(r, length);
    if (!raw || !length)
        return ZX_ZXI_REF_ERR_INVALID;
    if (*header == 1) {
        Reader frame = {raw, length};
        Status st = inflate_frame(opts, frame, inflated, sizeof(inflated));
        if (st != ZX_ZXI_REF_OK)
            return st;
        raw = inflated;
    } else if (*header || length != sizeof(inflated)) {
        return ZX_ZXI_REF_ERR_INVALID;
    }
    for (j = 0; j < 12; ++j) {
        unsigned s, sum = 0;
        for (s = 0; s < 256; ++s, raw += 2)
            if (!add_symbol(&models[j], s, le16(raw), &sum))
                return ZX_ZXI_REF_ERR_INVALID;
        if (sum != 4096)
            return ZX_ZXI_REF_ERR_INVALID;
    }
    return ZX_ZXI_REF_OK;
}

/* Decode directly into a tile-shaped window of an interleaved stripe. */
static Status tile(Reader *stream, const zx_zxi_ref_decode_opts *opts,
                   uint8_t *dst, size_t stride, unsigned w, unsigned h)
{
    const uint8_t *header = take(stream, 24);
    const size_t area = (size_t)w * h;
    Reader r;
    Model *models;
    uint8_t *planes;
    uint32_t states[4];
    unsigned c, x, y;
    Status st;
    if (!header || memcmp(header, "Z8MP", 4) || le32(header + 4) != w ||
        le32(header + 8) != h || le32(header + 12) || le32(header + 16) != 84)
        return ZX_ZXI_REF_ERR_INVALID;
    r.left = le32(header + 20);
    r.p = take(stream, r.left);
    if (!r.p)
        return ZX_ZXI_REF_ERR_INVALID;
    models = (Model *)malloc(12 * sizeof(*models));
    if (!models)
        return ZX_ZXI_REF_ERR_NOMEM;
    st = tile_tables(&r, opts, models);
    if (st != ZX_ZXI_REF_OK) {
        free(models);
        return st;
    }
    /* w,h are checked against their enclosing tile, both at most 512. */
    planes = (uint8_t *)malloc(3 * area);
    if (!planes) {
        free(models);
        return ZX_ZXI_REF_ERR_NOMEM;
    }
    st = ZX_ZXI_REF_ERR_INVALID;
    if (!read_states(&r, states))
        goto done;
    for (c = 0; c < 3; ++c) {
        for (y = 0; y < h; ++y) {
            size_t offset = c * area + (size_t)y * w;
            for (x = 0; x < w; ++x) {
                unsigned ctx = y ? tile_context(planes + offset - w, x, w, c) : 0;
                size_t k = offset + x;
                if (!read_symbol(&r, &states[k & 3], &models[4*c + ctx], &planes[k]))
                    goto done;
            }
        }
    }
    if (!finished(&r, states))
        goto done;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            size_t k = (size_t)y*w + x;
            uint8_t *pixel = dst + (size_t)y * stride + 3*x;
            for (c = 0; c < 3; ++c) {
                uint8_t *plane = planes + c * area;
                if (x) {
                    unsigned left = plane[k-1];
                    unsigned pred = y ? med(left, plane[k-w], plane[k-w-1]) : left;
                    plane[k] = (uint8_t)(plane[k] + pred);
                }
            }
            pixel[1] = planes[k];
            pixel[0] = (uint8_t)(pixel[1] + planes[area+k] - 128);
            pixel[2] = (uint8_t)(((pixel[0]+pixel[1]) / 2) + planes[2*area+k] - 128);
        }
    }
    st = ZX_ZXI_REF_OK;
done:
    free(planes);
    free(models);
    return st;
}

static void vertical8(const uint8_t *raw, uint8_t *dst, uint32_t w,
                      size_t area, unsigned channels)
{
    size_t k, plane_bytes = 1 + (area - 1) / 8;
    for (k = 0; k < area; ++k) {
        unsigned c, diff[3];
        uint8_t *pixel = dst + k * channels;
        const uint8_t *above = k >= w ? pixel - (size_t)w * channels : NULL;
        for (c = 0; c < 3; ++c) {
            unsigned bit, z = 0;
            for (bit = 0; bit < 8; ++bit) {
                uint8_t packed = raw[(8*c+bit)*plane_bytes + (k >> 3)];
                z |= (((unsigned)packed >> (k & 7)) & 1u) << bit;
            }
            diff[c] = unfold(z);
        }
        pixel[0] = (uint8_t)((above ? above[0] : 0) + diff[0] + diff[1]);
        pixel[1] = (uint8_t)((above ? above[1] : 0) + diff[0]);
        pixel[2] = (uint8_t)((above ? above[2] : 0) + diff[0] + diff[2]);
        if (channels == 4)
            pixel[3] = (uint8_t)((above ? above[3] : 0) + raw[24*plane_bytes+k]);
    }
}

static void vertical16(const uint8_t *raw, uint8_t *dst, uint32_t w,
                       size_t area, unsigned channels)
{
    size_t k;
    for (k = 0; k < area; ++k) {
        unsigned c, diff[4];
        uint8_t *pixel = dst + 2*k*channels;
        const uint8_t *above = k >= w ? pixel - 2*(size_t)w*channels : NULL;
        for (c = 0; c < channels; ++c) {
            const uint8_t *low = raw + 2*c*area + k;
            diff[c] = unfold(*low | ((unsigned)low[area] << 8));
        }
        pack(pixel, 2, (above ? le16(above) : 0) + diff[0] + diff[1]);
        pack(pixel+2, 2, (above ? le16(above+2) : 0) + diff[0]);
        pack(pixel+4, 2, (above ? le16(above+4) : 0) + diff[0] + diff[2]);
        if (channels == 4)
            pack(pixel+6, 2, (above ? le16(above+6) : 0) + diff[3]);
    }
}

static Status decode_block(Reader r, const zx_zxi_ref_info *i,
                           const zx_zxi_ref_decode_opts *opts, uint8_t *dst,
                           uint32_t w, uint32_t h)
{
    const size_t area = (size_t)w * h, total = area * pixel_bytes(i);
    const unsigned tag = *r.p; /* Directory rejects empty records. */
    if (i->is_zxti) {
        Status st = tile(&r, opts, dst, 3*(size_t)w, w, h);
        return st == ZX_ZXI_REF_OK && r.left ? ZX_ZXI_REF_ERR_INVALID : st;
    }
    if (i->family == 0 || (i->family == 2 && tag <= 1) ||
        (i->family == 3 && tag == 0))
        return high_depth(r, dst, w, h, i->channels, i->depth);
    take(&r, 1);
    if (i->family == 3 && tag == 4)
        return high_depth(r, dst, w, h, i->channels, i->depth);
    if (i->family == 3 && tag == 5) {
        uint32_t x;
        if (h > 512 || i->channels != 3)
            return ZX_ZXI_REF_ERR_INVALID;
        for (x = 0; x < w; x += 512) {
            Status st = tile(&r, opts, dst + 3*x, 3*(size_t)w, smaller(512,w-x), h);
            if (st != ZX_ZXI_REF_OK)
                return st;
        }
        return r.left ? ZX_ZXI_REF_ERR_INVALID : ZX_ZXI_REF_OK;
    }
    if (i->family == 3 && tag == 1)
        return inflate_frame(opts, r, dst, total);
    if (tag == 2) {
        size_t n = total;
        uint8_t *raw;
        Status st;
        if (!opts || !opts->zstd)
            return ZX_ZXI_REF_ERR_NEEDS_ZSTD;
        if (i->depth == 8)
            n = 24*(1+(area-1)/8) + (i->channels == 4 ? area : 0);
        raw = (uint8_t *)malloc(n);
        if (!raw)
            return ZX_ZXI_REF_ERR_NOMEM;
        st = inflate_frame(opts, r, raw, n);
        if (st == ZX_ZXI_REF_OK) {
            if (i->depth == 8)
                vertical8(raw, dst, w, area, i->channels);
            else
                vertical16(raw, dst, w, area, i->channels);
        }
        free(raw);
        return st;
    }
    return ZX_ZXI_REF_ERR_UNSUPPORTED;
}

zx_zxi_ref_status zx_zxi_ref_decode(const uint8_t *data, size_t size,
    const zx_zxi_ref_decode_opts *opts, uint8_t *dst, size_t dst_size,
    size_t dst_stride, zx_zxi_ref_info *out_info)
{
    Reader r = {data, size};
    Layout layout;
    zx_zxi_ref_rect roi;
    uint32_t k;
    size_t bpp, row_bytes, last_row;
    const uint8_t *entry;
    Status st;
    if (!data || !dst)
        return ZX_ZXI_REF_ERR_ARGUMENT;
    st = read_layout(r, &layout);
    if (st != ZX_ZXI_REF_OK)
        return st;
    roi.x = roi.y = 0;
    roi.width = layout.info.width;
    roi.height = layout.info.height;
    if (opts && opts->has_roi)
        roi = opts->roi;
    if (!roi.width || !roi.height || roi.x > layout.info.width ||
        roi.y > layout.info.height || roi.width > layout.info.width - roi.x ||
        roi.height > layout.info.height - roi.y)
        return ZX_ZXI_REF_ERR_ARGUMENT;
    bpp = pixel_bytes(&layout.info);
    if (!multiply(roi.width, bpp, &row_bytes))
        return ZX_ZXI_REF_ERR_BUFFER;
    if (!dst_stride)
        dst_stride = row_bytes;
    if (dst_stride < row_bytes ||
        !multiply(roi.height-1, dst_stride, &last_row) || last_row > dst_size ||
        row_bytes > dst_size-last_row)
        return ZX_ZXI_REF_ERR_BUFFER;
    r = layout.payload;
    entry = layout.table;
    for (k = 0; k < layout.count; ++k, entry += layout.entry_size) {
        uint32_t x = (k % layout.across) * layout.block_width;
        uint32_t y = (k / layout.across) * layout.info.stripe_rows;
        uint32_t w = smaller(layout.block_width, layout.info.width-x);
        uint32_t h = smaller(layout.info.stripe_rows, layout.info.height-y);
        uint32_t left = x > roi.x ? x : roi.x, top = y > roi.y ? y : roi.y;
        uint32_t right = smaller(x+w, roi.x+roi.width);
        uint32_t bottom = smaller(y+h, roi.y+roi.height);
        Reader block;
        size_t stride = w*bpp, bytes = stride*h;
        uint8_t *pixels;
        uint32_t j;
        block.left = layout.info.is_zxti ? le32(entry) : (size_t)le64(entry);
        block.p = take(&r, block.left); /* All record sizes checked by read_layout. */
        if (left >= right || top >= bottom)
            continue;
        pixels = (uint8_t *)malloc(bytes);
        if (!pixels)
            return ZX_ZXI_REF_ERR_NOMEM;
        st = decode_block(block, &layout.info, opts, pixels, w, h);
        if (st == ZX_ZXI_REF_OK)
            for (j = top; j < bottom; ++j)
                memcpy(dst + (j-roi.y)*dst_stride + (left-roi.x)*bpp,
                       pixels + (j-y)*stride + (left-x)*bpp, (right-left)*bpp);
        free(pixels);
        if (st != ZX_ZXI_REF_OK)
            return st;
    }
    if (out_info)
        *out_info = layout.info;
    return ZX_ZXI_REF_OK;
}

const char *zx_zxi_ref_status_string(zx_zxi_ref_status st)
{
    switch (st) {
    case ZX_ZXI_REF_OK: return "Success";
    case ZX_ZXI_REF_ERR_ARGUMENT: return "Invalid argument or region";
    case ZX_ZXI_REF_ERR_INVALID: return "Malformed input";
    case ZX_ZXI_REF_ERR_UNSUPPORTED: return "Unsupported profile or method";
    case ZX_ZXI_REF_ERR_NOMEM: return "Allocation failed";
    case ZX_ZXI_REF_ERR_NEEDS_ZSTD: return "A Zstandard callback is required";
    case ZX_ZXI_REF_ERR_BUFFER: return "Insufficient output stride or capacity";
    default: return "Unknown status";
    }
}
