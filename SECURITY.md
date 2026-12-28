# Reporting a security concern

Please send a brief private report to [support@zxcodec.com](mailto:support@zxcodec.com) with **ZX-Codec security report** in the subject. Keep sensitive details out of public issues, pull requests and benchmark logs.

Include the component, exact version or commit, operating system, architecture, and how you obtained the build. For a decoder built from source, include the compiler, relevant CMake options and whether the build uses bundled or system compression libraries. Describe the observed impact and what you expected to happen.

Start with a redacted description. Leave out customer media, private paths, personal information, credentials and proprietary code. If a sample is necessary, ask for a private transfer method before sending it. A small synthetic example is preferable.

## Checking the affected build

A source change can precede a new desktop installer, wheel or standalone exporter. Record the version of the artifact actually used. Consult the [changelog](CHANGELOG.md), the matching [release](https://github.com/7owel/ZX-Codec/releases) and the checksums supplied for that release. For a system-library build, check the versions provided by your platform.

Ordinary decoding errors with non-sensitive inputs can be filed using the [bug report form](https://github.com/7owel/ZX-Codec/issues/new?template=bug_report.yml).
