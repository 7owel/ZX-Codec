# Sample Credits & Third-Party Attribution

Publisher: **ZhenXiang (Wuxi) Technology Co., Ltd.** (`帧象（无锡）科技有限公司`)

For the v2.2.0 installer, the seven samples shipped inside `ZX-Codec-Setup-2.2.0-win-x64.exe` are either original works by ZhenXiang (Wuxi) Technology Co., Ltd. or derived from open-licensed public works listed below.

## Bundled Samples

1. **`01_Spiral_Glass_Dome_4K.zxi` (`01_旋转玻璃穹顶_4K.zxi`)**
   - Original architectural photograph by ZhenXiang (Wuxi) Technology Co., Ltd.
   - `2880 × 3840`, 8-bit sRGB, graded from 16-bit RAW master.

2. **`02_Five_Layers_P3_1080p.zxil` (`02_五层广色域设计稿_1080p.zxil`)**
   - Base imagery: Carina Nebula (`weic2205a`), **NASA, ESA, CSA, STScI** ([esawebb.org/images/weic2205a](https://esawebb.org/images/weic2205a/)), licensed under **CC BY 4.0**.
   - Framing and five-layer 16-bit Display P3 composition by ZhenXiang (Wuxi) Technology Co., Ltd.

3. **`03_Lone_Monk_HDR_1080p.zxf` (`03_孤僧多通道光影_1080p.zxf`)**
   - Source: *The Lone Monk*, **Carlo Bergonzini (Monorender) / Blender Foundation** ([blender.org/download/demo-files](https://www.blender.org/download/demo-files/)), licensed under **CC BY 4.0**.
   - Downsampled from 4K to `1920 × 1080` retaining 10 FP32 channels (Combined, Glossy Direct, Normal, and Depth).

4. **`04_Leica_SL2_47MP.zxraw` (`04_徕卡SL2_47MP原片.zxraw`)**
   - Source: Leica SL2 47 MP (`8424 × 5632`, 14-bit), **[raw.pixls.us](https://raw.pixls.us/) #7872**, dedicated under **CC0 1.0**.
   - Sanitized copy with GPS, serial numbers, MakerNote, XMP, artist, and owner tags stripped. Byte-exact DNG recovery preserves camera model, lens profile, exposure parameters, and recorded timestamp (`ISO 100`, `75 mm`, `f/2.8`, `1/200 s`).
   - **Adobe DNG Notice:** This product includes DNG technology under license by Adobe. (`本产品经 Adobe 许可使用 DNG 技术。`)
   - Adobe’s public DNG Specification Patent License requires this attribution. It implies no Adobe endorsement, certification or partnership. 该署名是 Adobe 公开 DNG 规范专利许可要求的合规标注，不代表 Adobe 官方背书、认证或合作。

5. **`05_Cave_Lion_1080p.zxv1` (`05_洞狮电影短片_1080p.zxv1`)**
   - Source: *Cave Lion*, **Blender Open Movies / Splash** ([blender.org/download/demo-files](https://www.blender.org/download/demo-files/)), licensed under **CC BY 4.0**.
   - First 24 frames resized without cropping, light denoising, and short audio fades (`1920 × 1080`, 8-bit 4:2:0, 24 fps, 48 kHz 24-bit PCM stereo).

6. **`06_Liquid_Glass_Alpha_1080p.zxv1` (`06_液态光学透明母带_1080p.zxv1`)**
   - Original 16-bit straight-alpha sequence by ZhenXiang (Wuxi) Technology Co., Ltd.
   - First 30 frames (`1920 × 1080`, 30 fps, 16-bit straight alpha retaining hidden RGB where `alpha == 0`, 48 kHz 24-bit PCM stereo).

7. **`07_Industrial_Battery_CT.z3` (`07_工业锂电池CT.z3`)**
   - Source: A. Vamvakeros, L. E. Salinas Farran (Battery Imaging Library), *`Li_Fe_S2_full-battery_recon`*, Zenodo ([doi:10.5281/zenodo.17010124](https://doi.org/10.5281/zenodo.17010124)), licensed under **CC BY 4.0**.
   - Central `304 × 304` crop downsampled `2 × 2 × 2` to `152 × 152 × 576` 16-bit volume for compact bundled inspection. Full-volume benchmarks use the full `1,152 × 1,142 × 1,142` (`3.01 GB`) dataset separately.

## 4K Pro Master Samples & Public Benchmark Datasets

- **Poly Haven HDRI (`autoshop_01_16k` & `studio_small_09_8k`):** [polyhaven.com](https://polyhaven.com/), dedicated under **CC0 1.0**.
- **Copernicus Sentinel-2 (`02_Tokyo_Bay_120MP.zxi`):** [dataspace.copernicus.eu](https://dataspace.copernicus.eu/), open Copernicus Earth observation data.
- **Blender Demo Files & Open Movies (`04_The_Lone_Monk_14ch.zxf` & `06_Cave_Lion_4K_24fps.zxv1`):** [blender.org/download/demo-files](https://www.blender.org/download/demo-files/), licensed under **CC BY 4.0**.
- **raw.pixls.us Multi-Brand Camera DNGs:** [raw.pixls.us](https://raw.pixls.us/) (Canon, Leica, Hasselblad, Pentax, Ricoh, Sigma, Blackmagic BMPCC), dedicated under **CC0 1.0**.
- **Research datasets for volumetric compression, including chest CT (`08_Chest_CT.z3`):** [The Cancer Imaging Archive (TCIA)](https://www.cancerimagingarchive.net/) and [NIH/NCI Imaging Data Commons (IDC)](https://portal.imaging.datacommons.cancer.gov/), de-identified public collections under **CC BY 4.0** (technical benchmark and demo only).

## License Links

- Creative Commons Attribution 4.0 International (CC BY 4.0): https://creativecommons.org/licenses/by/4.0/
- CC0 1.0 Universal Public Domain Dedication: https://creativecommons.org/publicdomain/zero/1.0/
