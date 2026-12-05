# 分发与许可说明 · Distribution and Licensing

[中文首页](../README.zh-CN.md) · [English](#english) · [格式规范与参考源码](public-updates.md)

## 公开参考源码与样件

- 仓库根目录 [LICENSE](../LICENSE)（Apache License 2.0）适用于 [`reference/zxi-strip/`](../reference/zxi-strip/README.md)、[`reference/ffmpeg/`](../reference/ffmpeg/README.md) 与 [`samples/verify_samples.py`](../samples/verify_samples.py) 中的第一方参考源码与脚本。
- [`samples/vectors/`](../samples/README.md) 与 `docs/demo/` 中的公开样件由 ZX-Codec 自制，可用于兼容性校验与功能演示（请保留署名 ZX-Codec）。
- Zstandard 1.5.7 构建依赖适用其 [上游 BSD 许可](https://github.com/facebook/zstd/blob/v1.5.7/LICENSE)（仓库内亦附 [Zstandard-LICENSE.txt](Zstandard-LICENSE.txt)）。项目标识、规范文档及预编译二进制发行包各自适用对应条款。

## Windows x64 预编译发行包（`v0.7.0`）

- 全部 7 个核心 Windows x64 `.zip` 发行包、`pyzx 0.5.0` Wheel、独立 `QuickLook.Plugin.ZX.qlplugin`、开箱演示包 `zx-showcase-samples.zip` 及 `SHA256SUMS.txt` 统一在 [v0.7.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0) 提供，供评估与创作/训练工作流使用。
- 每个发行包均内置与实际链接组件一致的第三方许可原文（涵盖 Adobe Photoshop SDK 声明、Blender OIIO / Imath / fmt 许可、`Zstandard` BSD、`LZ4` BSD、`libdeflate` MIT、`TinyEXR` / `OpenEXR PIZ` BSD、`miniz 1.15` Public Domain、`SIMDe` MIT/CC0、`fzstd` MIT、QuickLook 内外组件许可及 Zig 0.15.2 Wasm 运行时许可），不链接 `libjxl` 或 `skcms`。

---

<a id="english"></a>

## English

- The root [Apache-2.0 LICENSE](../LICENSE) covers first-party reference code and scripts under [`reference/zxi-strip/`](../reference/zxi-strip/README.md), [`reference/ffmpeg/`](../reference/ffmpeg/README.md), and [`samples/verify_samples.py`](../samples/verify_samples.py).
- Conformance files under [`samples/vectors/`](../samples/README.md) and `docs/demo/` were created by ZX-Codec and may be used for compatibility testing and demonstrations with attribution to ZX-Codec.
- Zstandard 1.5.7 uses its [upstream BSD license](https://github.com/facebook/zstd/blob/v1.5.7/LICENSE) (also copied in [Zstandard-LICENSE.txt](Zstandard-LICENSE.txt)). Project marks, format specifications, and prebuilt binary archives carry their respective terms.

### Windows x64 Release Packages (`v0.7.0`)

- All seven core Windows x64 `.zip` archives, the `pyzx 0.5.0` wheel, standalone `QuickLook.Plugin.ZX.qlplugin`, `zx-showcase-samples.zip`, and `SHA256SUMS.txt` are distributed on the [v0.7.0 GitHub Release](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0) for evaluation and workflow integration.
- Every archive bundles the third-party license texts matching its linked objects (Adobe Photoshop SDK notice, Blender OIIO / Imath / fmt notices, `Zstandard` BSD, `LZ4` BSD, `libdeflate` MIT, `TinyEXR` / `OpenEXR PIZ` BSD, `miniz 1.15` Public Domain, `SIMDe` MIT/CC0, `fzstd` MIT, QuickLook notices, and Zig 0.15.2 Wasm runtime notice), with no `libjxl` or `skcms` dependency.
