# zx-mcp

Local MCP stdio server for six ZX media formats. Apache-2.0 covers this adapter only.
Install Python 3.11 or later, NumPy, Pillow, the matching public `zx-codec` wheel, and the ZX desktop CLI.
The standard desktop installer does not bundle the optional standalone `zxv1_capi.dll` library. When it is absent, `zx_inspect` normally reports the video time base and nominal frame rate. Place `zxv1_capi.dll` beside `zx.exe` only if you have it and want measured average FPS.

本地 stdio 服务。适配器采用 Apache-2.0，解码器和样片沿用各自许可。安装 Python 3.11 以上、NumPy、Pillow、同版公开 `zx-codec` wheel 和桌面 CLI。标准桌面安装器未附带可选的独立 `zxv1_capi.dll`，缺失时 `zx_inspect` 会正常返回时间基和名义帧率。仅当另行放置了 `zxv1_capi.dll` 到 `zx.exe` 同目录时，才会按实际时间戳额外计算平均帧率。

```powershell
python -m pip install numpy pillow ./zx_codec-2.0.0-py3-none-win_amd64.whl
python server.py --zx C:/ZX/bin/zx.exe --root D:/Media --out D:/Previews
```

## Antigravity / Claude Desktop

Merge this into the MCP configuration. Replace all paths including the Python interpreter.
在两款客户端的 MCP 配置中合并下列条目。按本机位置替换所有路径并重启客户端。

```json
{"mcpServers":{"zx":{"command":"C:/Python/python.exe","args":["C:/ZX/zx-mcp/server.py","--zx","C:/ZX/bin/zx.exe","--root","D:/Media","--out","D:/Previews"]}}}
```

## Codex

Add to config.toml. 在 config.toml 中添加以下内容。

```toml
[mcp_servers.zx]
command = "C:/Python/python.exe"
args = ["C:/ZX/zx-mcp/server.py", "--zx", "C:/ZX/bin/zx.exe", "--root", "D:/Media", "--out", "D:/Previews"]
```

## Tools / 工具

- zx_inspect reads metadata, including layers and AOV names. 先传 path 读取图层、通道、体尺寸或视频时间基。
- zx_preview returns an inline image and file path. 传 layer、channel、frame 或 axis 和 slice。索引从 0 开始。轴向支持 XY、XZ、YZ。format 选 PNG 或 JPEG。
- zx_crop_roi reads rect [x,y,width,height] in local coordinates and saves native samples as NPY. 输入图层或切片局部坐标。浮点通道和灰度采用百分位拉伸，放大图仅作预览。ZXF 省略 channel 时裁第一个通道。视频按帧预览。
- Use absolute local paths inside --root. Outputs stay under --out until removed. Clients may send tool results to a remote model. 只授权需要的目录。客户端可能把工具结果传给在线模型，请先确认素材权限。文件拖放是否传递本地路径取决于客户端。

Run python selftest.py C:/ZX/bin/zx.exe D:/Media D:/Previews with the seven bundled samples.
使用七份内置样片运行上述自检。服务不启动桌面应用。
