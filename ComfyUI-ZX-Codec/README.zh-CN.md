# ComfyUI-ZX-Codec

[English](README.md)

在 ComfyUI 内读写 ZX-Codec 图像、分层文件、HDR 通道和无损视频。支持从本地 `.zxv1` 或 `.mov` 按帧号批量取图，也支持从支持 HTTP 区间读取的对象存储按坐标裁图。

## 安装

1. 在 ComfyUI 使用的 Python 环境中安装匹配系统和架构的 `zx-codec` 2.0.0 wheel（`zx-codec` wheel 支持 64 位 Python 3.10+，ComfyUI 与 PyTorch 推荐使用 Python 3.11+）。Windows x64 wheel 会在运行时按处理器与系统能力自动选择 AVX2 或 SSE2 实现。

   ```powershell
   python -m pip install "zx-codec==2.0.0"
   ```

2. 将此目录复制到 `ComfyUI/custom_nodes/ComfyUI-ZX-Codec/`，重启 ComfyUI。节点复用 ComfyUI 现有的 PyTorch，导入模块名为 `zxcodec`。
3. 全部 8 个节点仅需安装 `zx-codec` wheel 即可开箱使用。`ZXSaveResolveVideo` 直接调用 `zxcodec.write_video` 编码，并通过纯 Python 内置封装器生成 `.mov`，不依赖外部命令行工具。

## 节点

| 节点 ID | 用法 |
| --- | --- |
| `ZXSaveImage` / `ZXLoadImage` | 保存 8 位或 16 位无损 RGB 或直通 Alpha RGBA `.zxi`。读取本地 `.zxi`、`.zxil` 或 ZX Photo，`.zxil` 支持按图层、金字塔层级与 ROI 区域读取。 |
| `ZXSaveLayeredPhotoshop` | 将一个 `IMAGE` 批次写成按顺序命名的 `.zxil` 图层，支持 1 对 N 遮罩广播或逐层遮罩（数量不匹配时明确报错）及可选合成预览。 |
| `ZXSaveBlenderHDR` / `ZXLoadBlenderHDR` | 读写 `.zxf` 的 FP16 / FP32 Beauty、Depth.Z、Normal 和 Alpha（多张批次逐张写出独立编号 `.zxf`，`alpha_mode` 支持 `straight` 或 `premultiplied` RGB，写入时 `Depth.Z` 始终保留 FP32，可按名选通道读回）。 |
| `ZXSaveResolveVideo` | 直接通过 `zx-codec` wheel 输出无损 `.zxv1` 及可选达芬奇 `.mov`。内置三档：`straight_16_rgba`（默认，全范围 16 位 `gbrap16le` / `gbrp16le`，完整保留透明像素下的隐藏 RGB）、`straight_8_rgba`（8 位 `gbrap` / `gbrp`）与 `lossless_intermediate`（10 位 BT.709 `yuva444p10le` / `yuv444p10le`）。 |
| `ZXLoadVideoFrames` | 从本地 `.zxv1` 或 `.mov` 按帧号批量取帧，返回 `IMAGE`、`MASK`、原生张量和 JSON 元数据。 |
| `ZXLoadRemoteImage` | 用 HTTP(S) `206 Partial Content` 区间请求读取远程 `.zxi` / `.zxil`，返回 `IMAGE`、`MASK` 和本次传输统计。 |

`threads` 范围为 `0` 到 `64`，填 `0` 由编解码器自动选择并发（视频写入上限为 `32` 线程，ZX Photo 最多使用 `4` 线程）。批量视频读取通过 `workers` 选择 `1` 至 `32` 个解码工作线程。

### 本地批量取帧

在 `frame_indices` 中填写从零开始的帧号，如 `7,2,7`。输出按输入顺序排列并保留重复帧。解码器直接写入预分配的 CPU 张量。选择 `cuda` 时，主机暂存张量使用锁页内存，解码后向 CUDA 异步上传一次，并在目标设备上完成 `IMAGE` 和 `MASK` 预览转换。

`native_frames` 保留文件中解码出的精确整数样本。等尺寸平面采用 `(N, C, H, W)` 排列。4:2:2 / 4:2:0 等尺寸不等的平面按小端序装在 `(N, frame_bytes)` 紧凑字节行中。JSON 输出标明像素格式、平面尺寸、输出布局与预览矩阵。

`IMAGE` 会展开限幅 GBR 的黑白范围，或按 BT.709、BT.601、BT.2020 非恒定亮度矩阵转换 YUV。未标矩阵的 YUV 默认使用 BT.709，其他明确标记但未支持的矩阵会报错。预览按最近邻样本展开稀疏色度。自定义 HDR 传递函数与专业色彩处理可直接在下游消费 `native_frames` 和元数据。

### HTTP 裁图

填写远程 HTTP(S) 地址，支持对象存储签名 URL。用 `roi_xywh` 填写当前层级的 `x,y,宽,高`，例如 `32,64,128,96`。留空会读取当前层级整张图。`.zxil` 的 `layer_index=-1` 优先读取合成预览，没有预览时读第 0 层。

源站须返回 `206 Partial Content` 和匹配的 `Content-Range`。节点仅请求读取目标区域所需字节，遇到 `200 OK` 或区间不符时会立刻报错。统计中的 `http_range.payload_bytes` 为实际网络传输字节数，`object_bytes` 为对象总大小。

图像和视频读取的 `MASK` 默认沿 ComfyUI 约定，透明为 `1.0`。取消反转可直接取 Alpha，此时没有 Alpha 的素材返回全 `1.0`。标为预乘 Alpha 的 `.zxi` 会还原为直通 RGB 供 `IMAGE` 使用，而直通 Alpha 的 `.zxi` 与 `straight_16_rgba` 视频会逐位保留 `alpha == 0` 下的隐藏 RGB。

## 离线测试

在已安装 PyTorch、`pytest` 与 `zx-codec==2.0.0` wheel 的 Python 环境中，从本目录直接运行：

```console
pytest
```

全部用例使用已安装的 `zx-codec` wheel、确定性合成样件和本机回环 HTTP 服务离线运行，不依赖任何外部命令行程序。GPU 用例在 CUDA 不可用时自动跳过，如需强制要求 CUDA 实测并回读比对每一帧原生整数样本，可在运行前设置 `ZX_REQUIRE_CUDA_TEST=1`。
