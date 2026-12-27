# Notice on the Removal of Adobe Video Host Plug-ins Starting in `v2.1.0`

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)

---

## English Notice

Starting with `v2.1.0`, the public ZX-Codec installer and release packages no longer include native plug-ins for **Adobe Premiere Pro, After Effects, or Media Encoder** (formerly `ZXMediaCore.prm`, `ZXMediaCoreExport.prm`, and `ZX_AEIO.aex`).

This change reflects strict adherence to third-party SDK licensing boundaries and prudent stewardship of our independent intellectual property. Those video SDKs are governed by the **Adobe Developer Terms of Use (last updated June 18, 2024)**. Under Section 6.17 (*Regional Service Limitations*), unless specifically authorized by Adobe, developers are not permitted to use the Developer Tools in a Restricted Country—expressly defined to include mainland China—or to enable users in a Restricted Country to use the Developer Software. In addition, Section 6.12 (*Non-Blocking of Adobe Development*) imposes a broad intellectual-property non-assertion covenant covering the Developer Software as a whole, which survives termination under Section 14.4. To respect those contractual territorial restrictions and safeguard ZhenXiang's independent core codec intellectual property, we have elected to discontinue distribution of those three Adobe video plug-ins starting in `v2.1.0`.

### Unchanged Native Host Support & Recommended Workflows

- **Adobe Photoshop (`ZXI.8bi`) remains fully supported**: The Adobe Photoshop SDK is distributed under its own separate *Adobe Photoshop SDK License Agreement*, which contains no mainland China territorial restriction and scopes its patent non-assertion clause specifically to patents arising out of or in connection with that SDK or modifications made thereto.
- **All other native hosts and tools remain intact**: Native plug-ins for **DaVinci Resolve** (`ZXV1.dvcp`), **Blender**, and **Cinema 4D**, Windows Shell/QuickLook integration, the standalone **ZX-Codec Player** and **Viewer**, the Apache-2.0 open-source decoder library **`libzxdec`**, and the free standalone **ZX-Codec Exporter** (providing lossless export and `.mov`, PNG/TIFF sequence, and OpenEXR interchange with any post-production suite) remain fully included.

---

## 简体中文说明

自 `v2.1.0` 版本起，ZX-Codec 公开安装包与发行包不再包含面向 **Adobe Premiere Pro、After Effects 及 Media Encoder** 的原生插件（原 `ZXMediaCore.prm`、`ZXMediaCoreExport.prm` 与 `ZX_AEIO.aex`）。

作出这一调整完全出于对第三方 SDK 许可协议边界的严格尊重与公司自身知识产权合规管理。上述视频宿主开发工具包适用 **Adobe Developer Terms of Use（2024 年 6 月 18 日更新版）**，该条款第 6.17 条（Regional Service Limitations）规定，未经 Adobe 特别授权，不得在包括中国大陆在内的受限地区使用相关开发工具，亦不得向受限地区用户提供对应开发者软件。同时，该条款第 6.12 条（Non-Blocking of Adobe Development）包含覆盖整个开发者软件的宽泛知识产权不主张约定，且该约定在协议终止后仍持续有效。为避免触碰第三方区域许可限制并审慎保护帧象自主核心编解码知识产权，我们决定自 `v2.1.0` 起停止分发上述 3 款 Adobe 视频插件。

### 完整保留的原生宿主与替代工作流

- **Adobe Photoshop 原生插件（`ZXI.8bi`）完整保留**：Adobe Photoshop SDK 适用其独立的《Adobe Photoshop SDK License Agreement》，不含上述中国大陆地域限制条款，且其专利不主张范围仅限于该 SDK 本身及其修改。
- **其余原生创作宿主与工具链完整保留**：**DaVinci Resolve** 原生视频读写插件（`ZXV1.dvcp`）、**Blender** 插件、**Cinema 4D** 插件、Windows 系统外壳与 QuickLook 集成、独立 **ZX-Codec 播放器与看图器**、开源纯解码库 **`libzxdec`**（Apache-2.0）以及免费独立离线导出工具 **ZX-Codec Exporter**（支持一键无损导出或重封装标准 `.mov`、PNG / TIFF 序列与 OpenEXR，无缝衔接各类后期软件）均保持完整支持。

---

Back to [README.md](../README.md) · 返回 [README.zh-CN.md](../README.zh-CN.md) · [Commercial Licensing](../COMMERCIAL.md)
