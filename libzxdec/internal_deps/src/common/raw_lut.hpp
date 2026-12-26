// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace rw {
// The descriptor is independent of the v2 companion. Only the latter is
// checked during DNG export / verification. Neither changes the wire layout.
enum class LutSource {
    legacy_unavailable, // S1
    damaged_metadata,   // S2
    invalid_table,      // S3
    sensor_only, col1,  // S4a, S4b
    absent, present     // S5, S6
};

struct LutStatus {
    LutSource source;
    bool linearization_error;
    explicit LutStatus(LutSource s) : source(s),
        linearization_error(s == LutSource::legacy_unavailable ||
                            s == LutSource::damaged_metadata ||
                            s == LutSource::invalid_table) {}
};

// A table may occur exactly once in the image IFD graph, on the root
// or selected sensor. Even identical duplicates are ambiguous. Record
// errors before tag maps can overwrite entries. Resolve ownership only
// after sensor selection, so a broken directory still takes precedence.
struct LutScan {
    uint32_t owner = 0;
    const char* error = nullptr;
    static bool auxiliary_link(uint16_t id) {
        return id==34665 || id==34853 || id==40965; // EXIF, GPS, interoperability
    }

    void observe(uint32_t ifd, uint32_t kind, uint32_t count, bool in_range) {
        if (error) return;
        if (owner == ifd) error = "invalid DNG LinearizationTable: duplicate tag";
        else if (owner) error = "invalid DNG LinearizationTable: multiple IFDs";
        else if (kind != 3) error = "invalid DNG LinearizationTable: expected SHORT";
        else if (count == 0 || count > 65536) error = "invalid DNG LinearizationTable: invalid length";
        else if (!in_range) error = "invalid DNG LinearizationTable: payload outside metadata";
        owner = ifd;
    }
    const char* problem(uint32_t root, uint32_t sensor) const {
        if (error) return error;
        if (owner && owner != root && owner != sensor)
            return "invalid DNG LinearizationTable: unsupported IFD";
        return nullptr;
    }
};
} // namespace rw
