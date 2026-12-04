# FFmpeg 8.0.1 Integration Patch (`ZXV1` / `ZXF` / `ZX-Photo`)

[English](#english) · [中文首页](../../README.zh-CN.md) · [格式规范与参考源码](../../docs/public-updates.md)

## 中文说明

本目录提供面向 **FFmpeg 8.0.1** 上游源码树的干净集成补丁与 C ABI 桥接头文件：

- `ffmpeg-8.0.1-zx-v2.patch` — 为 `libavcodec` 与 `libavformat` 增加 `zxv1`（全帧内 10-bit `4:2:0` / `4:2:2` / `4:4:4` / `4:4:4:4` 与 16-bit 无损 `RGB` / `RGBA`，含 QuickTime `.mov` 与原生 `.zxv1` 封装/解复用）、`zxf`（多通道浮点 HDR 图像）与 `zxphoto`（自然摄影图像）支持。
- `zxv1_ffmpeg_sdk.h`、`zx_ffhdr.h`、`zx_ffphoto.h` — 对应的纯 C 桥接头文件（配合 [v0.6.1 Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1) 中的 `zxv1_capi` / 静态图像库链接）。

### 应用补丁与配置示例

在干净的 `ffmpeg-8.0.1` 源码根目录执行：

```bash
git apply /path/to/ffmpeg-8.0.1-zx-v2.patch
./configure --enable-libzxv1 --enable-libzxstill \
  --extra-cflags="-I/path/to/zx-sdk/include" \
  --extra-ldflags="-L/path/to/zx-sdk/lib"
make -j8
```

仅启用视频编解码与 MOV 复封时，可单独传入 `--enable-libzxv1`（链接 `zxv1_capi`）。

---

## English

Clean upstream patch and C ABI bridge headers for **FFmpeg 8.0.1**:

- `ffmpeg-8.0.1-zx-v2.patch` — Adds `libavcodec` encoders/decoders and `libavformat` muxers/demuxers for `zxv1` (all-intra 10-bit `4:2:0` / `4:2:2` / `4:4:4` / `4:4:4:4` and 16-bit lossless `RGB` / `RGBA` in both QuickTime `.mov` and native `.zxv1`), `zxf` (multichannel float HDR), and `zxphoto`.
- `zxv1_ffmpeg_sdk.h`, `zx_ffhdr.h`, `zx_ffphoto.h` — C ABI headers matching the libraries shipped in [v0.6.1 Core SDK 2.3](https://github.com/7owel/ZX-Codec/releases/tag/v0.6.1).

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
