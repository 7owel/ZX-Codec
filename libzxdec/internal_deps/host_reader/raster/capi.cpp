// SPDX-License-Identifier: Apache-2.0
#include "layers.hpp"
#include "../host_thread_slot.hpp"

#include <cstdio>

struct zxi_reader { zxi::Raster raster; };
struct zxi_layers_reader { zxi::Layers layers; };

namespace {
using namespace zxi;
zx_host::ThreadSlot<std::array<char,256>> errors;

void set_error(const char* message) noexcept {
    if (auto* text = errors.try_get())
        std::snprintf(text->data(), text->size(), "%s", message);
}

template<class Job>
zxi_status guard(const Job& job) noexcept {
    if (auto* text = errors.peek()) (*text)[0] = 0;
    try {
        job();
        return ZXI_OK;
    } catch (const Error& error) {
        set_error(error.what());
        return error.status;
    } catch (const std::bad_alloc& error) {
        set_error(error.what());
        return ZXI_OUT_OF_MEMORY;
    } catch (const std::length_error& error) {
        set_error(error.what());
        return ZXI_UNSUPPORTED;
    } catch (const std::exception& error) {
        set_error(error.what());
        return ZXI_INTERNAL_ERROR;
    } catch (...) {
        set_error("Unexpected codec error");
        return ZXI_INTERNAL_ERROR;
    }
}

template<class T>
T& checked(T* ptr) {
    require(ptr != nullptr, ZXI_INVALID_ARGUMENT, "Required argument is null");
    return *ptr;
}

zxi_bytes_view borrowed(View bytes) { return {bytes.data(),bytes.size()}; }

zxi_image read_image(const Raster& raster, const zxi_rect* roi, const Settings& settings,
                      zxi_read_stats* stats) {
    const auto region = region_for(raster.info.width,raster.info.height,roi);
    auto info = raster.info;
    info.width = region.width;
    info.height = region.height;
    return allocate_image(info,raster.icc,[&](const Destination& dest) {
        raster.read(region,settings,dest,stats);
    });
}
}

namespace zxi {
void clear_last_error() noexcept { if (auto* text = errors.peek()) (*text)[0] = 0; }
void set_last_error(const char* message) noexcept { set_error(message); }
}

extern "C" {
uint32_t zxi_abi_version(void) { return ZXI_ABI_VERSION; }

const char* zxi_status_string(zxi_status status) {
    switch (status) {
        case ZXI_OK: return "Success";
        case ZXI_INVALID_ARGUMENT: return "Invalid argument";
        case ZXI_UNSUPPORTED: return "Unsupported format or limit";
        case ZXI_CORRUPT: return "Malformed stream";
        case ZXI_IO_ERROR: return "File I/O error";
        case ZXI_OUT_OF_MEMORY: return "Out of memory";
        case ZXI_BUFFER_TOO_SMALL: return "Buffer too small";
        case ZXI_NOT_FOUND: return "Layer not found";
        case ZXI_AMBIGUOUS: return "Ambiguous layer name";
        case ZXI_INTERNAL_ERROR: return "Internal codec error";
        default: return "Unknown status";
    }
}

const char* zxi_last_error(void) {
    const auto* text = errors.peek();
    return text ? text->data() : "ZXI error storage unavailable";
}

void zxi_buffer_release(zxi_buffer* buffer) {
    if (!buffer) return;
    Release{}(buffer->data);
    *buffer = {};
}

void zxi_image_release(zxi_image* image) {
    if (!image) return;
    zxi_buffer_release(&image->pixels);
    zxi_buffer_release(&image->icc);
    *image = {};
}

zxi_status zxi_open_memory(const void* data, size_t size, zxi_reader** reader) {
    return guard([&] {
        checked(reader) = nullptr;
        *reader = new zxi_reader{Raster(memory_source(data,size))};
    });
}

zxi_status zxi_open_file(const char* path, zxi_reader** reader) {
    return guard([&] {
        checked(reader) = nullptr;
        *reader = new zxi_reader{Raster(file_source(path))};
    });
}

void zxi_close(zxi_reader* reader) { delete reader; }

zxi_status zxi_get_info(const zxi_reader* reader, zxi_image_info* info) {
    return guard([&] { checked(info) = checked(reader).raster.info; });
}

zxi_status zxi_get_icc(const zxi_reader* reader, zxi_bytes_view* icc) {
    return guard([&] { checked(icc) = borrowed(checked(reader).raster.icc); });
}

zxi_status zxi_get_display_metadata(const zxi_reader* reader, zx_image_metadata* metadata) {
    return guard([&] { checked(metadata) = checked(reader).raster.display_metadata; });
}

zxi_status zxi_read(const zxi_reader* reader, const zxi_rect* region, const zxi_options* options,
                    zxi_image* image, zxi_read_stats* stats) {
    return guard([&] {
        checked(image) = {};
        if (stats) *stats = {};
        *image = read_image(checked(reader).raster,region,settings(options),stats);
    });
}

zxi_status zxi_read_into(const zxi_reader* reader, const zxi_rect* region, const zxi_options* options,
                         void* data, size_t size, size_t stride, zxi_read_stats* stats) {
    return guard([&] {
        if (stats) *stats = {};
        const auto& raster = checked(reader).raster;
        const auto& i = raster.info;
        const auto r = region_for(i.width,i.height,region);
        raster.read(r,settings(options),destination_for(data,size,stride,r.width,r.height,
                                                        pixel_bytes(i.channels,i.depth)),stats);
    });
}

zxi_status zxi_decode_memory(const void* data, size_t size, const zxi_rect* region,
                             const zxi_options* options, zxi_image* image, zxi_read_stats* stats) {
    return guard([&] {
        checked(image) = {};
        if (stats) *stats = {};
        *image = read_image(Raster(memory_source(data,size)),region,settings(options),stats);
    });
}

zxi_status zxi_decode_file(const char* path, const zxi_rect* region, const zxi_options* options,
                           zxi_image* image, zxi_read_stats* stats) {
    return guard([&] {
        checked(image) = {};
        if (stats) *stats = {};
        *image = read_image(Raster(file_source(path)),region,settings(options),stats);
    });
}

zxi_status zxi_layers_open_memory(const void* data, size_t size, zxi_layers_reader** reader) {
    return guard([&] {
        checked(reader) = nullptr;
        *reader = new zxi_layers_reader{Layers(memory_source(data,size))};
    });
}

zxi_status zxi_layers_open_file(const char* path, zxi_layers_reader** reader) {
    return guard([&] {
        checked(reader) = nullptr;
        *reader = new zxi_layers_reader{Layers(file_source(path))};
    });
}

void zxi_layers_close(zxi_layers_reader* reader) { delete reader; }

zxi_status zxi_layers_get_info(const zxi_layers_reader* reader, zxi_layers_info* info) {
    return guard([&] { checked(info) = checked(reader).layers.info; });
}

zxi_status zxi_layers_get_icc(const zxi_layers_reader* reader, zxi_bytes_view* icc) {
    return guard([&] { checked(icc) = borrowed(checked(reader).layers.icc); });
}

zxi_status zxi_layers_get_layer(const zxi_layers_reader* reader, uint32_t index, zxi_layer_info* info) {
    return guard([&] {
        const auto& layers = checked(reader).layers;
        const auto& layer = layers.layer(index);
        checked(info) = {layer.name.c_str(),layer.bounds,layer.stored,layer.channels,layers.info.depth,
                         layer.channels == 4 ? uint32_t(ZXI_ALPHA_STRAIGHT) : uint32_t(ZXI_ALPHA_NONE),
                         layer.opacity,layer.blend,layer.visible,layer.offset,layer.size};
    });
}

zxi_status zxi_layers_find(const zxi_layers_reader* reader, const char* name, uint32_t* index) {
    return guard([&] { checked(index) = checked(reader).layers.index_for(name); });
}

zxi_status zxi_layers_read(const zxi_layers_reader* reader, uint32_t index, const zxi_rect* region,
                           const zxi_options* options, zxi_image* image, zxi_read_stats* stats) {
    return guard([&] {
        checked(image) = {};
        if (stats) *stats = {};
        *image = checked(reader).layers.read(index,region,settings(options),stats);
    });
}

zxi_status zxi_layers_read_into(const zxi_layers_reader* reader, uint32_t index, const zxi_rect* region,
                                const zxi_options* options, void* pixels, size_t size, size_t stride,
                                zxi_read_stats* stats) {
    return guard([&] {
        if (stats) *stats = {};
        checked(reader).layers.read_into(index,region,settings(options),pixels,size,stride,stats);
    });
}

zxi_status zxi_layers_read_all(const zxi_layers_reader* reader, const zxi_options* options,
                               zxi_image* images, size_t count) {
    return guard([&] {
        const auto& layers = checked(reader).layers;
        require(images && count == layers.count(), ZXI_INVALID_ARGUMENT, "Output array must fit all layers and preview");
        std::fill_n(images,count,zxi_image{});
        const auto config = settings(options);
        try {
            parallel(layers.count(),config.threads,[&](uint32_t i,uint32_t inner_threads) {
                auto inner = config;
                inner.threads = inner_threads;
                const auto index = i == layers.info.layer_count ? ZXI_PREVIEW_INDEX : i;
                images[i] = layers.read(index,nullptr,inner,nullptr);
            },true);
        } catch (...) {
            for (size_t i = 0; i < count; ++i) zxi_image_release(images+i);
            throw;
        }
    });
}
}

