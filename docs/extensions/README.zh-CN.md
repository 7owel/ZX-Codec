# ZX Codec for Blender

[English](README.md)

## 在 Blender 安装

此目录可供静态网站托管。部署到 ZX 项目的 GitHub Pages 后，拟用扩展源地址为 `https://7owel.github.io/ZX-Codec/extensions/index.json`。随目录提供的 ZIP 也可直接从磁盘安装。

1. 打开 **编辑 → 偏好设置 → 获取扩展**，允许在线访问。
2. 打开 **Repositories（仓库）**，点 **＋ → Add Remote Repository（添加远程仓库）**，粘贴扩展源地址并确认。
3. 刷新列表，搜索 **ZX Codec**，点 **Install（安装）** 并启用。以后刷新同一仓库即可查看并安装更新。
4. 在图像编辑器的 **Image** 菜单选 **Open ZXF Image** 打开图像，或选 **Save Image as ZXF** 写出当前四通道图像。浮点 RGBA 支持 HDR 数值与全透明像素中的颜色。

离线安装时，在获取扩展的菜单中选 **Install from Disk**，选择 `zx_codec-1.0.1-windows-x64.zip`。需要跟随后续更新时，请通过上方远程仓库安装。

如果之前手动运行过旧版 ZXF 菜单脚本，请先停用旧插件或关闭旧会话，然后按上面的步骤启用此扩展。两版使用相同的图像菜单命令。

## 支持范围

Windows x64（扩展包内置原生运行库自动按处理器切换基础 SSE2 或 AVX2 路径）。如需独立命令行 OIIO 插件包（`blender-zxf-windows-x64.zip`），需配合 Blender 5.2 宿主自带 OpenImageIO DLL、Python 3.12+ 及 MSVC 运行库。扩展清单最低版本为 Blender 4.2；已在 Blender 4.2.23 LTS、5.2.3 LTS 和 5.3.0 实测图像导入、导出。读取多通道 ZXF 为普通图像时，使用首个含 R、G、B 的通道组，缺省透明度为 1。普通图像导出使用当前图像缓冲区的四个浮点通道。

5.2.3 LTS 和 5.3.0 还支持多通道合成器工作流，分别使用宿主自带的 OpenImageIO 3.1.13.1 和 3.1.16.0。在合成器 **Node → Import ZXF AOVs** 中选择源文件与现有的工作目录，设置渲染尺寸与图像相同，完成一次渲染，再点 **Export Evaluated AOVs as ZXF**。保留源文件与中间 EXR 至导出完成。支持单 part、全分辨率扫描线数据，通道可混用 HALF、FLOAT 和 UINT32。Blender 4.2 使用图像编辑器工作流。

