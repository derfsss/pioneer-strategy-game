// QOI image decoder (the format of assets/*.qoi). Byte-order independent.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pio {
bool qoiDecode(const std::uint8_t* d, std::size_t size, int& width, int& height, std::vector<std::uint8_t>& rgba);
}
