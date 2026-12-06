# ComfyUI-ZX-Codec

[English](README.md)

在 ComfyUI 内读写 ZX 图像、分层文件、HDR 通道和视频。可从本地视频按帧号批量取图，也可从支持 HTTP 区间读取的对象存储按坐标裁图。

## 安装

1. 在 ComfyUI 使用的 Python 3.10 或更新版本中，安装适合系统和架构的 `zx-codec` 1.0.1 wheel。Windows x64 wheel 运行时根据处理器和操作系统支持选择 AVX2 加速或 SSE2 基础实现。

   ```powershell
   python -m pip install .\zx_codec-1.0.1-py3-none-win_amd64.whl
   ```

2. 将此目录复制到 `ComfyUI/custom_nodes/ComfyUI-ZX-Codec/`，重启 ComfyUI。节点使用 ComfyUI 现有的 PyTorch，插件导入名为 `zxcodec`。
3. 若使用 Resolve 编码档或需要输出 MOV，将支持 `encode-vl2-*`、`encode-matte-*` 和 `mux-mov` 的 ZX SDK 工具 `zxv1`（Windows 为 `zxv1.exe`）放入本目录的 `bin/`，也可设置 `ZX_SDK_BIN` 指向工具目录，或将工具加入 `PATH`。

## 节点

| 节点 ID | 用法 |
| --- | --- |
| `ZXSaveImage` / `ZXLoadImage` | 保存 8/16-bit RGB 或带遮罩的 RGBA `.zxi`。读取本地 ZXI、ZXIL 或 ZX Photo，ZXIL 可选图层、金字塔层级与 ROI。 |
| `ZXSaveLayeredPhotoshop` | 将一个 IMAGE 批次写成按顺序命名的 ZXIL 图层，支持 1 对 N 遮罩广播或逐层遮罩（数量不匹配时明确报错）及合成预览。 |
| `ZXSaveBlenderHDR` / `ZXLoadBlenderHDR` | 读写 ZXF 的 FP16 / FP32 Beauty、Depth、Normal 和 Alpha（多张批次逐张写出独立编号 `.zxf`；`alpha_mode` 支持按 `straight` 或 `premultiplied` 写出 RGB——v1.0.1 `.zxf` 头不单独写 Alpha 关联标记，下游查看时按所选模式查看；写入时 Depth.Z 始终保留 FP32，可按名选通道读回）。 |
| `ZXSaveResolveVideo` | 输出 `.zxv1` 和可选的 `.mov`，保留 Edit 4:2:2、Grade 4:4:4、Alpha Keep / Extend 档。只输出 `lossless_intermediate` ZXV1 时可直接用 wheel 写入，编码线程由 wheel 管理。 |
| `ZXLoadVideoFrames` | 从本地 ZXV1 / ZVL2 批量取帧，返回 IMAGE、MASK、原生张量和 JSON。 |
| `ZXLoadRemoteImage` | 用 HTTP(S) 区间请求读取远程 ZXI / ZXIL，返回 IMAGE、MASK 和此次传输的统计。 |

`threads` 从 1 到 64，填 0 由编解码器选择默认并发。ZX Photo 最多使用 4 个线程。批量视频读取通过 `workers` 选择 1 至 32 个解码工作线程。

### 本地批量取帧

在 `frame_indices` 中填写从零开始的帧号，如 `7,2,7`。输出按输入顺序排列，保留重复帧。解码器直接写入预分配的 CPU 张量。选择 `cuda` 时，CPU 张量使用锁页内存，解码后向 CUDA 上传一次。IMAGE 和 MASK 在所选设备上由原生样本转换。

`native_frames` 保留文件中解码出的整数样本。等尺寸平面用 `(N,C,H,W)` 排列。4:2:2 / 4:2:0 等尺寸不等的平面装在 `(N,frame_bytes)` 的字节行中，高位深样本为小端序。JSON 标明像素格式、平面尺寸、输出布局与预览矩阵。

IMAGE 会展开限幅 GBR 的黑白范围，或按 BT.709、BT.601、BT.2020 非恒定亮度矩阵转换 YUV。未标矩阵的 YUV 使用 BT.709，其他明确标记的矩阵会报错。预览按最近样本展开稀疏色度。HDR 的传递函数和专业色彩处理可沿原生样本及元数据在下游完成。

### HTTP 裁图

填写远程文件地址，可使用对象存储的签名 URL。用 `roi_xywh` 填写当前层级的 `x,y,宽,高`，例如 `32,64,128,96`。留空会读当前层级的整张图。ZXIL 的 `layer_index=-1` 优先读取合成预览，没有预览时读第一层。

源站须返回 `206 Partial Content` 和对应的 `Content-Range`。节点通过 SDK 仅请求读取该区域所需的字节，遇到 `200 OK` 时报告错误。统计中的 `http_range.payload_bytes` 为收到的响应体字节数，`object_bytes` 为对象完整大小。

图像和视频读取的 MASK 默认沿 ComfyUI 约定，透明为 1。取消反转可直接取 Alpha，此时没有 Alpha 的素材返回全 1。对于标为预乘 Alpha 的 ZXI，IMAGE 会还原为直通 RGB。标为直通 Alpha 的 ZXI 保留透明像素下的 RGB。

## 离线测试

在有 PyTorch、pytest 与上述 wheel 的 Python 环境中，从插件目录运行。完整套件还使用 ZX SDK 的 `zxv1` 和 `zphoto` 生成并回验 MOV / ZX Photo，其余样件由测试现场用 wheel 生成。HTTP 测试连接本机回环服务。

```console
pytest
```

GPU 用例会在 CUDA 不可用时标为跳过。需要 CUDA 实测才算通过时，在运行前设置 `ZX_REQUIRE_CUDA_TEST=1`。用例将原生张量从 CUDA 读回 CPU，比对每一帧的整数样本。这组测试覆盖节点执行与文件回读。宿主界面中的接线、显示和插件加载需在对应宿主完成验收。
