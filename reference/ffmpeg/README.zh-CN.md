# FFmpeg 8.0.1 集成补丁（`ZXV1` / `ZXF` / `ZX-Photo`）

[English](README.md) · [中文首页](../../README.zh-CN.md) · [格式规范与参考源码](../../docs/public-updates.zh-CN.md)

本目录提供面向 **FFmpeg 8.0.1** 上游源码树的干净集成补丁与 C ABI 桥接头文件：

- `ffmpeg-8.0.1-zx-v2.patch` — 为 `libavcodec` 与 `libavformat` 增加以下原生编解码与封装/解复用支持：
  - `libzxv1` / `.zxv1`：全帧内 8/10/12/16-bit `YUV`/`YUVA`（`4:2:0` / `4:2:2` / `4:4:4`）与 `GBR`/`GBRA` 视频，通过 `zxv1_alpha_mode` 编码器/复用器选项与流/帧元数据完整映射 `straight` / `premultiplied` / `unknown` / `none` 四态透明通道模式。
  - `libzxf` / `.zxf`：多通道浮点 HDR 图像。
  - `libzxphoto` / `.zxphoto`：自然摄影图像。
- `zxv1_ffmpeg_sdk.h`、`zx_ffhdr.h`、`zx_ffphoto.h` — 对应的纯 C 桥接头文件，直接匹配 [v1.0.1 Core SDK](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1)（`zx-core-sdk-windows-x64.zip`）中随附的导入库（`lib/zxv1_capi.lib`、`lib/zx_ffhdr.lib`、`lib/zx_ffphoto.lib`）与运行时 DLL（`zxv1_capi.dll`、`zx_ffhdr.dll`、`zx-ffphoto.dll`）。

### QuickTime `.mov` 能力边界说明

本 FFmpeg 上游补丁仅注册原生 `.zxv1` 容器复用/解复用，**不改动** FFmpeg 内置的 `mov` / `movenc` 封装表。如需与达芬奇或 Adobe 宿主互通 QuickTime `.mov`（`zxv1` / `zxva` 封装），请直接使用 Core SDK 随附的预编译命令行 `zxv1 mux-mov` 与 `zxv1 demux-mov`。

### 应用补丁与配置示例

在干净的 `ffmpeg-8.0.1` 源码根目录执行：

```bash
git apply /path/to/ffmpeg-8.0.1-zx-v2.patch
./configure --enable-libzxv1 --enable-libzxstill \
  --extra-cflags="-I/path/to/zx-sdk/include" \
  --extra-ldflags="-L/path/to/zx-sdk/lib"
make -j8
```

仅启用原生 `.zxv1` 视频编解码时，可单独传入 `--enable-libzxv1`（仅链接 `zxv1_capi`）；运行时请将 Core SDK 根目录中的对应 DLL 置于 `ffmpeg` 同目录或 `PATH` 中。
