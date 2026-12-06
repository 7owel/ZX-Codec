# ZX Studio 2.4

[简体中文](README.zh-CN.md)

Open ZX images, inspect render passes and compare pixels in your browser. The WebAssembly codec processes files locally.

## Run locally

In the unpacked directory, run:

```console
python -B serve.py
```

Open the address printed in the terminal. Select **Open file** or drag an image onto the workbench.

| Format | Controls |
| --- | --- |
| PNG, JPEG, ZXI | Open an image, compare pixels and save it as lossless ZXI or lossy ZX Photo. |
| ZXIL v1/v2 | View the embedded composite, toggle layers or pan the full-resolution tile region with the arrow keys. |
| ZXF1/ZXF2 | Inspect the composite, depth, normal and alpha planes. Set exposure from −6 to +6 EV, choose sRGB or Rec. 709, and switch Alpha mode (Auto / Straight / Premultiplied / Ignore Alpha). |
| ZX RAW | View the oriented half-resolution RGB preview for supported sensor files. |
| ZX Photo | Open ZXP1 or ZXL2 pictures and compare pixels with the 4× loupe. |

The interactive experiments include a real tile pyramid and an eight-channel floating-point image. Move the viewport, rearrange the bytes of a float, or inspect prediction residuals. Use `?lang=en` or `?lang=zh` in the URL to choose the interface language.

[Third-party notices](THIRD_PARTY_NOTICES.txt)
