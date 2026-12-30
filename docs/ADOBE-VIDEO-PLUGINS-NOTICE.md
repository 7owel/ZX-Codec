# Notice on the Removal of Adobe Video Host Plug-ins Starting in `v2.1.0`

**Publisher:** ZhenXiang (Wuxi) Technology Co., Ltd. (`帧象（无锡）科技有限公司`)

---

## English Notice

Since `v2.1.0`, public installers and release packages no longer include the Premiere Pro, After Effects and Media Encoder plug-ins (formerly `ZXMediaCore.prm`, `ZXMediaCoreExport.prm` and `ZX_AEIO.aex`). ZhenXiang (Wuxi) Technology Co., Ltd., a mainland China developer, chose to stop distributing them. Adobe did not request their removal.

Under [Adobe Developer Terms of Use, June 18, 2024, §6.17](https://wwwimages2.adobe.com/content/dam/cc/en/legal/servicetou/Developer-Terms-en_US-20240618.pdf#page=6), mainland China is a restricted country. Without specific Adobe authorization, developers may neither use the covered Developer Tools there nor enable users there to use the Developer Software. We chose to discontinue these releases in the absence of specific written authorization. Eligible developers may distribute compiled plug-ins outside Adobe marketplaces where their terms permit, without redistributing SDK headers or source. The separate [China RSL 2024v1](https://www.adobe.com/legal/terms/enterprise-licensing/rsl-ww.html), effective May 15, 2024, concerns a limited set of enterprise on-demand services. It provides regional context and imposes no removal order on ZX-Codec.

Photoshop’s `ZXI.8bi` remains included under the separate Adobe Photoshop SDK License Agreement. For interchange, use the standalone `ZX-Codec-Exporter` within its license and [format matrix](SUPPORTED-FORMATS.md). Use OpenEXR for supported multichannel images or PNG/TIFF sequences where supported. For 16-bit straight alpha, keep the PNG sequence and timing manifest together. Rewrapping ZXV1 in `.mov` still requires a compatible decoder.

---

## 简体中文说明

从 `v2.1.0` 起，公开安装包和发行包停止分发 Premiere Pro、After Effects 和 Media Encoder 插件（原 `ZXMediaCore.prm`、`ZXMediaCoreExport.prm` 和 `ZX_AEIO.aex`）。这是位于中国大陆的帧象（无锡）科技有限公司主动决定的，Adobe 没有要求下架。

[Adobe 开发者使用条款 2024 年 6 月 18 日版第 6.17 条](https://wwwimages2.adobe.com/content/dam/cc/en/legal/servicetou/Developer-Terms-en_US-20240618.pdf#page=6)将中国大陆列入受限地区。未经 Adobe 特别授权，开发者不能在当地使用条款涵盖的开发工具，也不能让当地用户使用相应的开发者软件。在没有专项书面授权的情况下，我们主动停发了这三款插件。符合条件的开发者仍可在适用条款允许时通过 Adobe 市场以外的渠道分发编译好的插件，不随包分发 SDK 头文件或源代码。另行适用的[中国大陆 RSL 2024v1](https://www.adobe.com/legal/terms/enterprise-licensing/rsl-ww.html)自 2024 年 5 月 15 日生效，只涉及部分企业按需服务。它提供地域许可背景，没有要求 ZX-Codec 下架插件。

Photoshop 插件 `ZXI.8bi` 依单独的 Photoshop SDK 许可协议继续随包提供。使用独立的 `ZX-Codec-Exporter` 交换文件时，请遵守许可和[格式支持表](SUPPORTED-FORMATS.md)。受支持的多通道图像可导出 OpenEXR，适用时也可用 PNG 或 TIFF 序列。16 位直通透明视频请把 PNG 序列和时序清单放在一起。将 ZXV1 重封装进 `.mov` 后仍需兼容解码器。

---

Back to [README.md](../README.md) · 返回 [README.zh-CN.md](../README.zh-CN.md) · [Commercial Licensing](../COMMERCIAL.md)
