# ZX Codec nodes for ComfyUI

[简体中文](README.zh-CN.md)

Use the eight nodes in the ZX menu to read and write images, HDR render passes, layered Photoshop files and video frames.

## Installation

Install the ZX Codec wheel for your operating system in the Python environment used by ComfyUI. Copy this folder into `ComfyUI/custom_nodes/` and restart ComfyUI. The nodes use ComfyUI's existing PyTorch installation. For Resolve encoding profiles or MOV output, place the Core SDK's `zxv1` executable in this node folder's `bin/` directory or set `ZX_SDK_BIN` to its directory.

| Node ID | Operation |
| --- | --- |
| ZXSaveImage / ZXLoadImage | Write 8- or 16-bit RGB(A) ZXI and read supported ZXI, ZXIL or ZX Photo images. Select layers, pyramid levels and crop regions for ZXIL. |
| ZXSaveLayeredPhotoshop | Save an IMAGE batch as ordered ZXIL layers, with optional 1-to-N broadcast or per-layer masks and composite (mismatched mask counts raise an error). |
| ZXSaveBlenderHDR / ZXLoadBlenderHDR | Save or read Beauty, Depth, Normal and Alpha channels in ZXF (multi-item batches save one numbered `.zxf` per item; `alpha_mode` supports `straight` or `premultiplied` RGB encoding — `.zxf` does not store a separate alpha-association tag in v1.0.1, so select the matching mode in downstream viewers; keeps `Depth.Z` in 32-bit float). |
| ZXSaveResolveVideo | Save a .zxv1 video or optionally wrap it in MOV. |
| ZXLoadVideoFrames | Read zero-based frame indices, preserving order and duplicates. Outputs include IMAGE, MASK, native samples and JSON metadata. |
| ZXLoadRemoteImage | Read a crop from ZXI or ZXIL via HTTP range requests. The server must support 206 Partial Content. |

For a remote crop, enter x, y, width and height in `roi_xywh`. MASK follows ComfyUI's convention that 1 means transparent. To use alpha directly, turn off mask inversion.

## Offline tests

In the same Python environment, install pytest and run `pytest` from this folder. The full suite uses `zxv1` and `zphoto` from the Core SDK. Set `ZX_SDK_BIN` to their directory if they are outside `bin/` and `PATH`.
