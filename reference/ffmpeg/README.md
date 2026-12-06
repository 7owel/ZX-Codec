# FFmpeg 8.0.1 integration patch

[简体中文](README.zh-CN.md)


Clean upstream patch and C ABI bridge headers for **FFmpeg 8.0.1**:

- `ffmpeg-8.0.1-zx-v2.patch` — Adds `libavcodec` encoders/decoders and `libavformat` muxers/demuxers for `zxv1` (all-intra 10-bit `4:2:0` / `4:2:2` / `4:4:4` / `4:4:4:4` and 16-bit lossless `RGB` / `RGBA` in both QuickTime `.mov` and native `.zxv1`), `zxf` (multichannel float HDR), and `zxphoto`.
- `zxv1_ffmpeg_sdk.h`, `zx_ffhdr.h`, `zx_ffphoto.h` — C ABI headers matching the libraries shipped in [v1.0.0 Core SDK](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.0).

### Applying and Building

From a clean `ffmpeg-8.0.1` source tree:

```bash
git apply /path/to/ffmpeg-8.0.1-zx-v2.patch
./configure --enable-libzxv1 --enable-libzxstill \
  --extra-cflags="-I/path/to/zx-sdk/include" \
  --extra-ldflags="-L/path/to/zx-sdk/lib"
make -j8
```

For `ZXV1` video and QuickTime `.mov` muxing/demuxing only, pass `--enable-libzxv1` alone.
