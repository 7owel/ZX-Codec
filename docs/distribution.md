<a id="english"></a>

# Distribution

[简体中文](distribution.zh-CN.md)




This page defines the licensing, redistribution, and verification terms for the four asset classes in ZX-Codec `v1.0.1`:

1. **Public specifications, reference code, and scripts (Apache-2.0)**: Bilingual bitstream specifications (`docs/specs/`), public conformance vectors and verifiers (`samples/`), the C++20 strip reference ([`reference/zxi-strip`](../reference/zxi-strip/README.md)), the FFmpeg 8.0.1 bridge ([`reference/ffmpeg`](../reference/ffmpeg/README.md)), and ComfyUI integration scripts are licensed under the [Apache-2.0 license](../LICENSE).
2. **Prebuilt native binaries and plug-ins (free closed-source binaries)**: Four-platform Python wheels (`zx-codec`), the Core SDK, desktop tools (`ZX Viewer`, `ZX Player`, QuickLook plug-in), and unofficial community host plug-ins are distributed as closed-source prebuilt binaries. They are free to download and use in personal, academic, and commercial creative or ML training workflows. Unmodified redistribution of official archives is permitted provided `THIRD_PARTY_NOTICES.txt` and all bundled license files remain intact; production encoder source rights and commercial repackaging rights are reserved by the copyright holder (Xie Zheng / 7owel).
3. **Third-party components and host SDK notices**: Every archive bundles verbatim upstream license texts and `THIRD_PARTY_NOTICES.txt` matching its linked libraries (including Zstandard, libdeflate, LZ4, SIMDe, and applicable host SDK notices).
4. **Showcase media (`zx-showcase-samples.zip`)**: Provided strictly for evaluation and local verification of ZX tools. Software terms do not grant separate commercial media reuse rights.
5. **Integrity verification and code signing**: Current Windows PE binaries do not carry an Authenticode signature, and macOS ARM64 binaries carry ad-hoc signatures (not Apple-notarized). Always verify downloaded archives against the matching release's `SHA256SUMS.txt` before execution.

[v1.0.1 release assets](https://github.com/7owel/ZX-Codec/releases/tag/v1.0.1) · [Zstandard license](Zstandard-LICENSE.txt)
