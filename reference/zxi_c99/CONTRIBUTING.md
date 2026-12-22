# Contributing to the C99 reference decoder

Keep the library portable C99 and its public header usable from C++.
Keep the scalar implementation in one file. Changes must build from this
directory alone. Use only public format references and redistributable,
synthetic or explicitly licensed fixtures. Include source and license
attribution. Contributions to this directory are under Apache-2.0.

For a change, describe the observable behavior, affected specification
sections, memory bounds and compatibility impact. Preserve enum numbers,
structure layouts and function signatures within an ABI. Exercise both
builds in the [README](README.md), including a build with
`-DZX_ZXI_REF_WERROR=ON`. For packaging changes, install to a fresh prefix
and link a separate consumer.

Add a small regression case with independently derived bytes and hashes.
Keep historical inputs unchanged. Never refresh expected results from
the decoder under test. Any correction to a frozen answer needs a
documented derivation and separate review. See [vector conventions](vectors/README.md).

Report possible vulnerabilities [privately](SECURITY.md).
