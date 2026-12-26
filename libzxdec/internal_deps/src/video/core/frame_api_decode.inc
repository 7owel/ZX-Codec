// SPDX-License-Identifier: Apache-2.0
void decode_frame(std::span<const uint8_t> payload, const std::vector<Plane>& planes,
                  unsigned bits, std::vector<uint8_t>& raw, DecodeStats* stats = nullptr);
void decode_into(std::span<const uint8_t> payload, const std::vector<Plane>& planes,
                 unsigned bits, std::span<uint8_t> raw, unsigned plane_workers = 1,
                 DecodeStats* stats = nullptr, bool stream_output = true,
                 ReaderDecodeScratch* reader_scratch = nullptr);
void decode_into_worker(std::span<const uint8_t> payload, const std::vector<Plane>& planes,
                        unsigned bits, std::span<uint8_t> raw, FrameDecodeScratch& scratch);
