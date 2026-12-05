# 更新日志 · Changelog

[中文首页](README.zh-CN.md) · [English Home](README.md) · [v0.7.0 发行页](https://github.com/7owel/ZX-Codec/releases/tag/v0.7.0) · [格式规范与参考源码](docs/public-updates.md)

## v0.7.0

### 中文

- Windows 总安装包会识别兼容组件。看图和播放器使用官方图标，安装后注册图片和视频文件、即时刷新资源管理器。已有默认应用由用户在 Windows 设置中选择。
- Photoshop ZXI 0.5.2 支持两级栅格组、23 种混合模式和 FP32 平面重开。达芬奇 ZXV1 0.5.4 新增帧内并行和顺序单遍写入。Blender ZXF 0.5.3 新增多通道并行写入。
- Windows 看图优先使用 D3D11 与 Direct2D，播放器优先 D3D11。随包提供实拍、多层、RAW、浮点通道和真 16 位透明动效。QuickLook 新增旋转与 4096 像素预览，另有独立安装件和 2.013 亿像素旗舰样件包。
- pyzx 0.5.0 可从同一 Python 进程读取大图局部、指定渲染通道、感光值和随机视频帧。[实测数据](docs/BENCHMARKS.zh-CN.md)

### English

- The Windows setup kit detects compatible components. Viewer and Player ship with official icons and register their file types with immediate Explorer refresh. Users can review existing default apps in Windows Settings.
- Photoshop ZXI 0.5.2 supports two levels of raster groups, 23 blend modes, and reopening FP32 images. Resolve ZXV1 0.5.4 adds frame-parallel encoding and a single-pass path for ordered output. Blender ZXF 0.5.3 adds parallel multichannel writes.
- Viewer prefers D3D11 with Direct2D and Player prefers D3D11. Included media covers photography, layers, RAW, float passes and 16-bit alpha. QuickLook adds rotation and 4096-pixel previews. A separate showcase includes the full 201.3 MP image.
- pyzx 0.5.0 reads image regions, individual render channels, sensor samples and random video frames within the Python process. [Measurements](docs/BENCHMARKS.md)

---

## v0.6.1（2026-12-04）· 唯一主干工程构建、多核无损写端提速与全仓规范化发布

- 建立单一 CMake 主干冷启动构建与 `docs/`、`reference/`、`samples/` 公开仓库结构；完成 `ZXIL v2 Compact` 两亿像素 4 核写入（`1.09 s`）、`ZXF2` 4K 11 通道 4 核读写与 `ZX-RAW` 17 款相机 Bayer 无损对比基线。
