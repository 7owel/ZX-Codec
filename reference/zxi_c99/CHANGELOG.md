# C99 reference decoder changes

## 2.0.0 (2026-12-22)

- Established library version macros and ABI 1 for the existing public API.
- Added standalone CMake builds, an exported target and pkg-config metadata.
- Added native and Python conformance checks, versioned fixtures and examples
  with optional Zstandard support.
- Documented format coverage, memory budgets and partial-read validation.

The scalar decoder and accepted bitstream syntax are unchanged.
