#ifndef ZX_FFHDR_H
#define ZX_FFHDR_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct zx_hdr_frame {
    int width, height, channels, bytes_per_sample;
    const uint8_t *planes[4]; /* G B R A, tightly packed */
    void *owner;
} zx_hdr_frame;
typedef struct zx_hdr_packet {
    const uint8_t *data;
    size_t size;
    void *owner;
} zx_hdr_packet;
int zx_ffhdr_decode(const uint8_t *packet, size_t size, uint64_t max_pixels, zx_hdr_frame *out);
void zx_ffhdr_release(zx_hdr_frame *frame);
int zx_ffhdr_encode(int w, int h, int channels, int bytes_per_sample,
                    uint8_t *const planes[], const int strides[], zx_hdr_packet *out);
void zx_ffhdr_packet_release(zx_hdr_packet *packet);
#ifdef __cplusplus
}
#endif
#endif
