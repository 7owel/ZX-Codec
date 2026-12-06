# ZX Studio 2.4（WebAssembly 网页工作室）

[English](README.md)

在本地浏览器中体验 `ZXI`、`ZXIL`、`ZXF`、`ZX-RAW` 与 `ZX-Photo` 静态图像编解码与检查，所有像素均在浏览器本地内存中处理，不上传服务器。

## 本地启动方法

在本目录运行：

```bash
python -B serve.py
```

随后在浏览器打开终端输出的 `http://127.0.0.1:...` 地址，拖入本地图片或点击 「打开文件」：

| 格式 | 支持操作 |
| --- | --- |
| `PNG` / `JPEG` / `ZXI` | 打开、对比像素差异、转存为无损 `ZXI` 或有损 `ZX-Photo` |
| `ZXIL v1 / v2` | 查看内嵌合成预览、单独开关图层、`1:1 region` 按需读取局部瓦片并用方向键平移 |
| `ZXF1 / ZXF2` | 查看综合色彩、自动归一化的深度、法线和棋盘格透明度。综合色彩支持 −6 至 +6 EV、sRGB / Rec.709 显示曲线以及透明模式切换（自动 / 直通 / 预乘 / 忽略 Alpha）。大画幅按整幅构图生成预览 |
| `ZX-RAW` | 预览包含色彩标定的半尺寸旋正 RGB 选片图像 |
| `ZX-Photo` | 读取 `ZXP1` / `ZXL2` 图像并支持 `4×` 像素放大镜对比 |

内部原理实验室附真实 ZXIL v2 瓦片金字塔和 8 通道 ZXF2 样图，可拖动取景、逐字节观察浮点转置、对照整数预测和逐像素还原。网址可用 `?lang=zh` 或 `?lang=en` 指定语言。

第三方许可声明见同目录 [`THIRD_PARTY_NOTICES.txt`](THIRD_PARTY_NOTICES.txt)。
