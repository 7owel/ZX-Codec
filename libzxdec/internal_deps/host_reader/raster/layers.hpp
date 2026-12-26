// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "internal.hpp"

namespace zxi {
struct Layer {
    std::string name;
    zxi_rect bounds{}, stored{};
    uint32_t channels = 0, opacity = 0, blend = 0, visible = 0;
    uint64_t offset = 0, size = 0;
};

class Layers {
public:
    explicit Layers(Slice data);
    const Layer& layer(uint32_t index) const;
    uint32_t index_for(const char* name) const;
    uint32_t count() const;
    zxi_image read(uint32_t index, const zxi_rect* region, const Settings& options,
                   zxi_read_stats* stats) const;
    void read_into(uint32_t index, const zxi_rect* region, const Settings& options, void* pixels,
                   size_t size, size_t stride, zxi_read_stats* stats) const;

    zxi_layers_info info{};
    Bytes icc;
private:
    struct Selection {
        zxi_rect requested, overlap;
        std::unique_ptr<Raster> raster;
    };
    Selection select(const Layer& target, const zxi_rect* region) const;
    void render(const Selection& selection, const Layer& target, const Settings& options,
                const Destination& output, zxi_read_stats* stats) const;

    Slice data_;
    std::vector<Layer> layers_;
    uint64_t metadata_bytes_ = 0;
};
}

