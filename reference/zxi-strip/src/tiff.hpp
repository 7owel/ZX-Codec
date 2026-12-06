#pragma once

#include "zxi_strip.hpp"

namespace zxi_strip::tiff {

Image read(const std::filesystem::path& path);
void write(const std::filesystem::path& path, const Image& image);

}
