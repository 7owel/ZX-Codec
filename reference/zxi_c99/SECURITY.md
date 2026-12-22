# Reporting a security issue

Use the repository's [private vulnerability report form](https://github.com/7owel/ZX-Codec/security/advisories/new)
when available. Confirm that GitHub indicates a private report before
attaching details. If the form is unavailable, ask the maintainers in a
public issue for a private contact method. Include only the contact request.
Keep files, reproduction steps and diagnostics private.

Include the library version, platform, compiler, callback and dependency
versions, resource limits, observed behavior and a minimal synthetic input.
Remove personal data, embedded profiles and proprietary content before
sharing. Send reproductions only through a confirmed private channel.

## Scope

This policy covers the current 2.0.x C99 reference library and its bundled
examples and tests. Historical fixtures document compatibility. They do
not establish support for old binaries. Report issues in external
dependencies to their maintainers as well.

For untrusted input, budget bytes, pixels, per-block memory, callback
resources and time before decoding. Probe checks framing only. See
[security limits](docs/security-limits.md) for the exact bounds and
[format support](docs/format-support-matrix.md) for partial reads.
