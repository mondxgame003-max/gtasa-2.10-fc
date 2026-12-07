// Minimal PNG decoder (8-bit RGB/RGBA, non-interlaced) with its own inflate: no zlib/libpng dependency.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace flowui {
bool DecodePng(const uint8_t *data, size_t size, int &w, int &h, std::vector<uint8_t> &rgba);
}
