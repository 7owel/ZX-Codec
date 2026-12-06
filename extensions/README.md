# ZX Codec for Blender

[简体中文](README.zh-CN.md)

## Install in Blender

After this directory is hosted at the ZX project’s GitHub Pages root, the intended repository URL is `https://7owel.github.io/ZX-Codec/extensions/index.json`.

In **Edit → Preferences → Get Extensions**, allow online access. Open **Repositories**, click **＋ → Add Remote Repository**, enter the URL and refresh the list. Search for **ZX Codec**, choose **Install** and enable the extension. Refresh this same repository to find and install later versions. For offline installation, choose **Install from Disk** and select the ZIP inside `extensions/`.

If you previously ran the legacy ZXF menu script, disable that add-on or close the old session before enabling this extension. Both versions use the same Image Editor operator names.

Use **Image → Open ZXF Image** or **Image → Save Image as ZXF** in the Image Editor. Windows x64 is required (the bundled native runtime selects baseline SSE2 or accelerated AVX2 at runtime). The separate standalone OIIO package (`blender-zxf-windows-x64.zip`) targets Blender 5.2 and requires matching host OpenImageIO DLLs, Python 3.12+, and the Microsoft Visual C++ Redistributable. Image import and export were tested in Blender 4.2.23 LTS, 5.2.3 LTS and 5.3.0. Import selects the first RGB channel group and defaults missing alpha to one. Export writes all four channels of the current image buffer as 32-bit float.

Blender 5.2.3 LTS and 5.3.0 also support compositor AOV import and export with their bundled OpenImageIO 3.1.13.1 and 3.1.16.0, respectively. Use **Node → Import ZXF AOVs**, choose an existing buffer directory, match the render dimensions to the image, render, and choose **Export Evaluated AOVs as ZXF**. Keep the source and EXR buffers until export finishes. Single-part full-resolution scanline data can contain HALF, FLOAT and UINT32 planes.

