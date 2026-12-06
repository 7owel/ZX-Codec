# FFmpeg 8.0.1 integration patch

[简体中文](README.zh-CN.md)

Clean upstream patch and C ABI bridge headers for **FFmpeg 8.0.1**:

- `ffmpeg-8.0.1-zx-v2.patch` — Adds `libavcodec` encoders/decoders and `libavformat` native muxers/demuxers for:
  - `libzxv1` / `.zxv1`: all-intra 8/10/12/16-bit `YUV`/`YUVA` (`4:2:0`, `4:2:2`, `4:4:4`) and `GBR`/`GBRA` video with explicit `straight` / `premultiplied` / `unknown` / `none` alpha mode mapping via the `zxv1_alpha_mode` encoder/muxer `AVOption` and `zxv1_alpha_mode` stream/frame metadata.
  - `libzxf` / `.zxf`: multichannel floating-point HDR still images.
  - `libzxphoto` / `.zxphoto`: natural photo still images.
- `zxv1_ffmpeg_sdk.h`, `zx_ffhdr.h`, `zx_ffphoto.h` — C ABI bridge headers matching the import libraries (`lib/zxv1_capi.lib`, `lib/zx_ffhdr.lib`, `lib/zx_ffphoto.lib`) and runtime DLLs (`zxv1_capi.dll`, `zx_ffhdr.dll`, `zx-ffphoto.dll`) shipped in [v1.0.1 Core SDK](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1) (`zx-core-sdk-windows-x64.zip`).

### QuickTime `.mov` Scope

This upstream FFmpeg patch registers native `.zxv1` container muxing/demuxing only and does **not** patch FFmpeg's `mov`/`movenc` ISOM codec tables. To wrap or unwrap QuickTime `.mov` (`zxv1` / `zxva`) containers for DaVinci Resolve or Adobe hosts, use the prebuilt `zxv1 mux-mov` and `zxv1 demux-mov` commands in `zx-core-sdk-windows-x64.zip`.

### Applying and Building

From a clean `ffmpeg-8.0.1` source tree:

```bash
git apply /path/to/ffmpeg-8.0.1-zx-v2.patch
./configure --enable-libzxv1 --enable-libzxstill \
  --extra-cflags="-I/path/to/zx-sdk/include" \
  --extra-ldflags="-L/path/to/zx-sdk/lib"
make -j8
```

For native `.zxv1` video only, pass `--enable-libzxv1` alone (links `zxv1_capi`). Ensure the matching DLLs from the Core SDK root sit alongside the built `ffmpeg` binary at runtime.
