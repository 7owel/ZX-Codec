[English](README.md)


<a id="zh"></a>

## 中文说明

不依赖任何第三方包的独立位级一致性测试向量，每次提交均由 GitHub Actions 使用 Python 3.14 标准库自动校验像素、透明隐藏色、图层目录与时间戳。

### 本机往返测试（`benchmark_quick.py`）

本例使用专有读写包 `zx-codec`，适用 [EULA v7](../docs/licenses/LICENSE-FREEWARE-EULA.zh-CN.txt)。只读包 `pyzxdec` 无法编码。运行 `python -m pip install zx-codec==2.2.2 numpy` 后，在仓库根目录执行下列命令。

```sh
python -B samples/benchmark_quick.py
```

脚本使用固定随机种子在内存中生成多类典型张量（16 位 RGBA 渐变加微噪、高冗余渐变、不可压缩纯随机噪声、含 `alpha == 0` 隐藏非零 RGB 的 16 位直通透明图、8 位 RGB 以及 4 通道 32 位浮点 HDR），与标准库 `zlib` 及本机已装可选对照库（`Pillow`、`tifffile`、`zarr`）同口径比对体积、压缩比（含纯噪声防膨胀字节数）与编解码耗时，并对每项执行 `np.array_equal` 与 SHA-256 逐位一致断言。传入 `--c99-bin <zxi_ref_c99_test 路径>` 时还可验证 Python 预编译写端与 Apache-2.0 C99 参考解码器的跨实现逐位一致。
