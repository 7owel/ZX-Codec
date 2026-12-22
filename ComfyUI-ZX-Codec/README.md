# ZX-Codec Nodes for ComfyUI

[简体中文](README.zh-CN.md)

Read and write lossless ZX-Codec images, multi-layer Photoshop workfiles, multi-pass HDR renders, and lossless video clips directly inside ComfyUI. Load frame batches from local `.zxv1` or `.mov` clips by frame index, or crop remote `.zxi` / `.zxil` images over HTTP range requests.

## Installation

1. Install the `zx-codec` 2.0.0 wheel matching your OS and architecture in the Python environment used by ComfyUI (the `zx-codec` wheel supports 64-bit Python 3.10+, and ComfyUI / PyTorch workflows are recommended on Python 3.11+). The Windows x64 wheel selects AVX2 or SSE2 at runtime according to CPU and OS capabilities.

   ```powershell
   python -m pip install "zx-codec==2.0.0"
   ```

2. Copy this folder to `ComfyUI/custom_nodes/ComfyUI-ZX-Codec/` and restart ComfyUI. The nodes reuse ComfyUI's existing PyTorch installation and import `zxcodec`.
3. All eight nodes run out of the box with the `zx-codec` wheel alone. `ZXSaveResolveVideo` encodes directly through `zxcodec.write_video` and wraps `.mov` containers in pure Python with no external CLI binary required.

## Nodes

| Node ID | Operation |
| --- | --- |
| `ZXSaveImage` / `ZXLoadImage` | Save 8-bit or 16-bit lossless RGB or straight-alpha RGBA `.zxi` images. Read local `.zxi`, `.zxil`, or ZX Photo files, with layer, pyramid level, and ROI selection for `.zxil`. |
| `ZXSaveLayeredPhotoshop` | Save an `IMAGE` batch as ordered `.zxil` layers with optional 1-to-N broadcast or per-layer masks (mismatched mask counts raise an error) and an optional composite preview. |
| `ZXSaveBlenderHDR` / `ZXLoadBlenderHDR` | Read and write FP16 or FP32 `Beauty`, `Depth.Z`, `Normal`, and `A` channels in `.zxf`. Multi-item batches write one numbered `.zxf` per frame, `alpha_mode` supports `straight` or `premultiplied` RGB, and `Depth.Z` is always preserved in FP32. |
| `ZXSaveResolveVideo` | Export lossless `.zxv1` and optional DaVinci Resolve `.mov` directly through the `zx-codec` wheel. Profiles include `straight_16_rgba` (default, full-range 16-bit `gbrap16le` / `gbrp16le` preserving hidden RGB behind transparent pixels), `straight_8_rgba` (8-bit `gbrap` / `gbrp`), and `lossless_intermediate` (10-bit BT.709 `yuva444p10le` / `yuv444p10le`). |
| `ZXLoadVideoFrames` | Read zero-based frame batches from local `.zxv1` or `.mov` clips, returning `IMAGE`, `MASK`, `native_frames`, and JSON metadata. |
| `ZXLoadRemoteImage` | Read a crop from a remote `.zxi` or `.zxil` image via HTTP(S) `206 Partial Content` range requests, returning `IMAGE`, `MASK`, and transfer statistics. |

`threads` accepts `0` (automatic concurrency) or `1` through `64` (`ZXSaveResolveVideo` caps encoder threads at `32`, and ZX Photo reads use up to `4` threads). Batch video decoding uses `workers` from `1` to `32`.

### Local Batch Video Loading

Enter comma-separated zero-based frame indices in `frame_indices`, such as `7,2,7`. Output frames follow the requested order and keep duplicates. The decoder writes directly into a preallocated CPU tensor. When `device="cuda"` is selected, the host staging tensor uses pinned memory and performs a single asynchronous upload to CUDA, then converts `IMAGE` and `MASK` on the target device.

`native_frames` preserves exact decoded integer samples. Equal-sized planes use `(N, C, H, W)` layout. Subsampled formats such as 4:2:2 or 4:2:0 are stored in packed `(N, frame_bytes)` rows with little-endian high-bit-depth samples. The JSON output reports pixel format, plane shapes, native layout, and preview matrix.

`IMAGE` previews expand limited-range GBR or convert YUV using BT.709, BT.601, or BT.2020 non-constant luminance matrices. Untagged YUV defaults to BT.709, while unsupported explicit matrices raise an error. Subsampled chroma is expanded by nearest-sample replication for preview. Downstream nodes can consume `native_frames` and metadata directly for custom HDR or color pipelines.

### HTTP Range Cropping

Provide an HTTP or HTTPS URL (including signed object-storage URLs). Set `roi_xywh` to `x,y,width,height` at the selected pyramid level, such as `32,64,128,96`, or leave it blank to read the full level. For `.zxil`, `layer_index=-1` reads the composite preview when present or layer `0` otherwise.

The origin server must return `206 Partial Content` with a matching `Content-Range` header. Responses with `200 OK` or mismatched ranges fail fast instead of downloading the whole object. `http_range.payload_bytes` reports bytes fetched over the wire, and `object_bytes` reports total object size.

`MASK` follows ComfyUI's convention where `1.0` means transparent. Turn off mask inversion to use direct alpha (opaque inputs without alpha return `1.0`). Associated-alpha `.zxi` inputs are unpremultiplied into straight RGB for `IMAGE`, while straight-alpha `.zxi` and `straight_16_rgba` video preserve RGB values under `alpha == 0`.

## Offline Tests

In a Python environment with PyTorch, `pytest`, and `zx-codec==2.0.0`, run from this folder:

```console
pytest
```

All tests run offline against the installed `zx-codec` wheel with deterministic fixtures and a local loopback HTTP server, with no external CLI tools required. CUDA tests skip automatically when CUDA is unavailable, or set `ZX_REQUIRE_CUDA_TEST=1` to require CUDA execution and verify every uploaded native sample back on CPU.
