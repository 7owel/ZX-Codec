// SPDX-License-Identifier: Apache-2.0
#include "layers.hpp"

namespace zxi {
namespace {
constexpr std::array<Byte,4> magic{'Z','X','I','L'};
constexpr size_t fixed_header = 64, fixed_entry = 64;
constexpr uint32_t max_layers = 65535;

bool within(zxi_rect b, zxi_rect parent) {
    return b.width && b.height && b.x >= parent.x && b.y >= parent.y &&
        b.x <= parent.x+parent.width && b.y <= parent.y+parent.height &&
        b.width <= parent.x+parent.width-b.x && b.height <= parent.y+parent.height-b.y;
}

zxi_rect rect_at(View bytes, size_t offset) {
    return {static_cast<uint32_t>(le(bytes,offset,4)), static_cast<uint32_t>(le(bytes,offset+4,4)),
            static_cast<uint32_t>(le(bytes,offset+8,4)), static_cast<uint32_t>(le(bytes,offset+12,4))};
}

zxi_rect intersect(zxi_rect a, zxi_rect b) {
    const auto x = std::max(a.x,b.x), y = std::max(a.y,b.y);
    const auto right = std::min(a.x+a.width,b.x+b.width);
    const auto bottom = std::min(a.y+a.height,b.y+b.height);
    if (right <= x || bottom <= y) return {};
    return {x,y,right-x,bottom-y};
}

uint32_t alpha_for(uint32_t ch) { return ch == 4 ? ZXI_ALPHA_STRAIGHT : ZXI_ALPHA_NONE; }

void check_canvas(uint32_t w, uint32_t h, uint32_t depth, zxi_status status) {
    validate_layout(w,h,4,depth,ZXI_ALPHA_STRAIGHT,status);
}

void bounds_check(const Layer& layer, zxi_rect canvas, bool preview, zxi_status invalid) {
    require(within(layer.bounds,canvas), invalid, "Layer bounds exceed the canvas");
    require(layer.visible <= 1 && layer.opacity <= UINT16_MAX && layer.blend <= ZXI_BLEND_OVERLAY,
            invalid, "Invalid layer visibility, opacity or blend");
    require(layer.channels == 4 || (preview && layer.channels == 3), invalid,
            "Editable layers must be RGBA");
    if (preview) {
        require(layer.bounds.x == 0 && layer.bounds.y == 0 && layer.visible == 1 &&
                layer.opacity == UINT16_MAX && layer.blend == ZXI_BLEND_NORMAL,
                invalid, "Invalid preview properties");
    }
}

uint32_t payload_index(uint32_t order, uint32_t layer_count, bool preview) {
    if (!preview) return order;
    return order == 0 ? layer_count : order - 1;
}
}

Layers::Layers(Slice data) : data_(std::move(data)) {
    Bytes scratch;
    const auto header = data_.get(0,fixed_header,scratch);
    require(std::equal(magic.begin(),magic.end(),header.begin()), ZXI_UNSUPPORTED, "Unsupported ZXIL signature");
    require(le(header,4,2) == 1 && !le(header,12,4), ZXI_UNSUPPORTED, "Unsupported ZXIL version or feature");
    const auto header_bytes = le(header,8,2);
    const auto stride = static_cast<size_t>(le(header,10,2));
    const auto directory = le(header,48,8);
    require(header_bytes >= fixed_header && stride >= fixed_entry && directory >= header_bytes,
            ZXI_CORRUPT, "Invalid ZXIL header or entry size");
    info = {static_cast<uint32_t>(le(header,16,4)),static_cast<uint32_t>(le(header,20,4)),
            static_cast<uint32_t>(le(header,24,4)),static_cast<uint32_t>(le(header,28,4)),
            static_cast<uint32_t>(le(header,32,4)),le(header,40,8)};
    check_canvas(info.width,info.height,info.depth,ZXI_UNSUPPORTED);
    require(info.layer_count && info.layer_count <= max_layers && info.has_preview <= 1,
            ZXI_CORRUPT, "Invalid ZXIL layer count or preview flag");
    const auto names_size = static_cast<size_t>(le(header,36,4));
    const auto canvas = zxi_rect{0,0,info.width,info.height};
    const auto directory_bytes = product(count(),stride);
    require(directory <= data_.size && directory_bytes <= data_.size-directory,
            ZXI_CORRUPT, "Truncated ZXIL directory");
    const auto names_at = directory + directory_bytes;
    require(names_size <= data_.size-names_at, ZXI_CORRUPT, "Truncated ZXIL names");
    const auto icc_at = names_at + names_size;
    require(info.icc_size <= data_.size-icc_at, ZXI_CORRUPT, "Truncated ZXIL ICC");
    metadata_bytes_ = icc_at + info.icc_size;
    Bytes names_scratch;
    const auto names = data_.get(names_at,names_size,names_scratch);
    const auto raw_entries = data_.get(directory,directory_bytes,scratch);
    layers_.reserve(count());
    for (uint32_t i = 0; i < count(); ++i) {
        const auto slot = raw_entries.subspan(size_t(i)*stride,fixed_entry);
        const auto name_at = host_size(le(slot,32,4)), name_length = host_size(le(slot,36,4));
        const bool preview = i == info.layer_count;
        require(name_at <= names.size() && name_length <= names.size()-name_at &&
                (preview ? !name_length : name_length > 0), ZXI_CORRUPT, "Invalid ZXIL name range");
        Layer layer;
        if (name_length) layer.name.assign(reinterpret_cast<const char*>(names.data()+name_at),name_length);
        require(valid_utf8(layer.name), ZXI_CORRUPT, "Invalid UTF-8 layer name");
        layer.bounds = rect_at(slot,0);
        layer.stored = rect_at(slot,16);
        layer.opacity = static_cast<uint32_t>(le(slot,40,2));
        layer.blend = slot[42];
        layer.visible = slot[43];
        layer.channels = slot[44];
        require(le(slot,45,3) == 0, ZXI_UNSUPPORTED, "Unknown required ZXIL entry bits");
        layer.offset = le(slot,48,8);
        layer.size = le(slot,56,8);
        bounds_check(layer,canvas,preview,ZXI_CORRUPT);
        if (layer.size) {
            require(within(layer.stored,layer.bounds), ZXI_CORRUPT, "Payload bounds exceed the layer");
            if (preview) {
                require(layer.stored.width == layer.bounds.width && layer.stored.height == layer.bounds.height,
                        ZXI_CORRUPT, "Preview must fill its own bounds");
            }
        } else {
            const auto b = layer.stored;
            require(!preview && !layer.offset && !b.x && !b.y && !b.width && !b.height,
                    ZXI_CORRUPT, "Invalid empty layer");
        }
        layers_.push_back(std::move(layer));
    }
    uint64_t position = metadata_bytes_;
    for (uint32_t order = 0; order < count(); ++order) {
        const auto& layer = layers_[payload_index(order,info.layer_count,info.has_preview != 0)];
        if (!layer.size) continue;
        require(layer.offset == position && layer.size <= data_.size-position, ZXI_CORRUPT,
                "Overlapping or invalid ZXIL payload ranges");
        position += layer.size;
    }
    require(position == data_.size, ZXI_CORRUPT, "Unexpected bytes after ZXIL payloads");
    const auto profile = data_.get(icc_at,host_size(info.icc_size),scratch);
    if (!profile.empty()) icc.assign(profile.begin(),profile.end());
}

const Layer& Layers::layer(uint32_t index) const {
    if (index == ZXI_PREVIEW_INDEX) {
        require(info.has_preview != 0, ZXI_NOT_FOUND, "Document has no preview");
        return layers_.back();
    }
    require(index < info.layer_count, ZXI_NOT_FOUND, "Layer index is out of range");
    return layers_[index];
}

uint32_t Layers::index_for(const char* name) const {
    require(name && *name && valid_utf8(name), ZXI_INVALID_ARGUMENT, "Expected a nonempty UTF-8 layer name");
    uint32_t found = ZXI_PREVIEW_INDEX;
    for (uint32_t i = 0; i < info.layer_count; ++i) {
        if (layers_[i].name != name) continue;
        require(found == ZXI_PREVIEW_INDEX, ZXI_AMBIGUOUS, "Layer name is duplicated; use its index");
        found = i;
    }
    require(found != ZXI_PREVIEW_INDEX, ZXI_NOT_FOUND, "Layer name was not found");
    return found;
}

uint32_t Layers::count() const { return info.layer_count + info.has_preview; }

Layers::Selection Layers::select(const Layer& target, const zxi_rect* region) const {
    auto requested = region_for(target.bounds.width,target.bounds.height,region);
    requested.x += target.bounds.x;
    requested.y += target.bounds.y;
    Selection selection{requested,intersect(requested,target.stored),nullptr};
    if (selection.overlap.width) {
        auto part = data_.sub(target.offset,target.size);
        if (part.source->callback) {
            // Read only this part on the COM caller before parallel decoding.
            require(part.size <= (uint64_t(1) << 30), ZXI_UNSUPPORTED,
                    "Layer stream exceeds the 1 GiB input limit");
            auto owned = std::make_shared<Bytes>();
            const auto view = part.get(0, host_size(part.size), *owned);
            part = memory_source(view.data(), view.size());
            part.source->backing = std::move(owned);
        }
        selection.raster = std::make_unique<Raster>(std::move(part));
        const auto& found = selection.raster->info;
        require(found.width == target.stored.width && found.height == target.stored.height &&
                found.channels == target.channels && found.depth == info.depth &&
                found.alpha == alpha_for(target.channels) && !found.icc_size,
                ZXI_CORRUPT, "Nested raster contradicts the layer directory");
    }
    return selection;
}

void Layers::render(const Selection& selection, const Layer& target, const Settings& options,
                    const Destination& dest, zxi_read_stats* stats) const {
    const auto& r = selection.requested;
    const auto& b = selection.overlap;
    const auto sample = pixel_bytes(target.channels,info.depth);
    if (r.width != b.width || r.height != b.height) {
        const auto row = product(r.width,sample);
        for (uint32_t y = 0; y < r.height; ++y) std::memset(dest.bytes.data()+y*dest.stride,0,row);
    }
    zxi_read_stats decoded{};
    if (selection.raster) {
        const zxi_rect inner{b.x-target.stored.x,b.y-target.stored.y,b.width,b.height};
        const auto at = (b.y-r.y)*dest.stride + (b.x-r.x)*sample;
        selection.raster->read(inner,options,{dest.bytes.subspan(at),dest.stride},stats ? &decoded : nullptr);
    }
    if (stats) {
        decoded.metadata_bytes += metadata_bytes_;
        *stats = decoded;
    }
}

zxi_image Layers::read(uint32_t index, const zxi_rect* region, const Settings& options,
                       zxi_read_stats* stats) const {
    const auto& target = layer(index);
    const auto selection = select(target,region);
    const auto r = selection.requested;
    const auto stripe_rows = selection.raster ? selection.raster->info.stripe_rows : 0;
    return allocate_image({r.width,r.height,target.channels,info.depth,alpha_for(target.channels),
                           stripe_rows,info.icc_size},icc,[&](const Destination& dest) {
        render(selection,target,options,dest,stats);
    });
}

void Layers::read_into(uint32_t index, const zxi_rect* region, const Settings& options, void* pixels,
                       size_t size, size_t stride, zxi_read_stats* stats) const {
    const auto& target = layer(index);
    const auto selection = select(target,region);
    const auto r = selection.requested;
    render(selection,target,options,destination_for(pixels,size,stride,r.width,r.height,
                                                     pixel_bytes(target.channels,info.depth)),stats);
}
}

