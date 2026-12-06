#ifndef ZX_FFPHOTO_H
#define ZX_FFPHOTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZX_FFPHOTO_OK = 0,
    ZX_FFPHOTO_INVALID = -1,
    ZX_FFPHOTO_NOMEM = -2
};

typedef struct ZXFFPhotoFrame {
    uint32_t width;
    uint32_t height;
    uint8_t channels;
    uint8_t storage_bits;
    uint8_t has_cicp;
    uint8_t has_significant_bits;
    uint8_t cicp[4];
    uint8_t significant_bits[4];
    const uint16_t *pixels;
    const uint8_t *icc;
    size_t icc_size;
    void *owner;
} ZXFFPhotoFrame;

typedef struct ZXFFPhotoPacket {
    const uint8_t *data;
    size_t size;
    void *owner;
} ZXFFPhotoPacket;

/* Match the installed Step 1 reader's ZXH revisions and classic ZXP1. */
int zx_ffphoto_match(const uint8_t *data, size_t size);

/* Decode into an empty frame. RGB(A) is interleaved, native-endian, and always
 * full-range 16-bit. The returned data lives until zx_ffphoto_release(). */
int zx_ffphoto_decode(const uint8_t *data, size_t size, uint64_t max_pixels,
                      ZXFFPhotoFrame *frame);
void zx_ffphoto_release(ZXFFPhotoFrame *frame);

/* Encode full-range interleaved RGB(A)16 using Step 1. A zero budget uses
 * quality alone. The packet owns its bytes until zx_ffphoto_packet_release(). */
int zx_ffphoto_encode(const ZXFFPhotoFrame *frame, size_t pixel_words,
                      int quality, uint32_t budget, ZXFFPhotoPacket *packet);
void zx_ffphoto_packet_release(ZXFFPhotoPacket *packet);

#ifdef __cplusplus
}
#endif

#endif
