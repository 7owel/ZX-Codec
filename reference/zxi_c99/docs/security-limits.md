# Resource limits for untrusted input

## Framing and dimensions

The caller owns the complete encoded input. Limit its byte length **before**
reading it into memory. The API uses `size_t` and has no smaller global file
budget. ICC length is a 32-bit byte count within the input. Treat the slice
as opaque untrusted bytes and budget any separate profile parser.

Both dimensions must be 1–300,000. The dimensional ceiling is
90,000,000,000 pixels, with no lower global pixel cap. A full RGBA16 output
at that ceiling would require 720,000,000,000 packed bytes. The framing
checks alone are insufficient admission control.

## Budget output and working memory separately

Let `B = channels * (depth == 8 ? 1 : 2)`. Use checked arithmetic throughout.
Reject multiplication if the second operand is nonzero and the first exceeds
`SIZE_MAX / second`. Check addition against `SIZE_MAX - addend`.

- **Output** for a nonempty requested region needs `row = width * B`.
  Zero stride selects `row`. Otherwise require `stride >= row`.
  Check `(height - 1) * stride + row` against capacity and policy before
  allocating. Never alias input and output. Discard the output on error.
- **Block** memory is allocated even for a one-pixel ROI. The library
  expands one intersecting record at a time. Compute the upper bound
  `A = block_width * stripe_rows` using the probed full width for ZXI27S
  and `min(width, 512)` for ZXTI. The block pixel buffer `A * B` cannot
  exceed 2^30 bytes. ZXTI blocks are at most 512 × 512 × 3 bytes.
- **Additional scratch** depends on the method. Predicted stripes may need
  one component plane of `A * (depth == 8 ? 1 : 2)` bytes. Vertical
  Zstandard residuals need `A * B` bytes at depth 16, or
  `24 * ceil(A / 8) + (channels == 4 ? A : 0)` at depth 8.
  A tile can require 12 entropy models (about 60 KiB combined),
  three byte planes of up to 512 × 512 pixels each and a 6,144-byte
  table on the stack. These allocations are additional to the block,
  caller buffers, stack overhead and any external decoder state.
- **Zstandard** resource limits belong to the callback. Accept exactly one
  dictionary-free frame, consume all input and write exactly the supplied
  capacity. Reject errors, extra frames, trailing bytes and size mismatches.
  The [example](../examples/zstd_callback.c) rejects declared windows above
  8 MiB before decompression, even if the entire output fits in one call.
  It checks the window descriptor or, for a single segment, the frame
  content size. It also sets the streaming decoder window limit to 8 MiB.
  A window cap does not cap total process memory or CPU time.
  A stricter callback can reject otherwise valid frames.

## Batch processing

Set smaller application-specific limits on encoded bytes, full dimensions,
pixel count, ICC length, block memory, output and concurrent jobs. A useful
first check is `width <= pixel_budget / height` after a successful probe.
Reserve enough for peak per-job memory across all workers. Use isolated
workers with process memory limits, deadlines and cancellation. Keep
external libraries patched. Even small crops scan the entire directory.

A probe validates the directory. An ROI expands only intersecting records.
Use a full decode to exercise every payload and compare a trusted external
digest for integrity. A syntactically valid change can alter pixels without
a decode error.
