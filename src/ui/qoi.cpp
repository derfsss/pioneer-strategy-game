#include "ui/qoi.hpp"

namespace pio {

bool qoiDecode(const std::uint8_t* d, std::size_t size, int& width, int& height, std::vector<std::uint8_t>& rgba) {
    if (size < 14 + 8 || d[0] != 'q' || d[1] != 'o' || d[2] != 'i' || d[3] != 'f') return false;
    auto be32 = [&](std::size_t at) {
        return (std::uint32_t(d[at]) << 24) | (std::uint32_t(d[at + 1]) << 16) | (std::uint32_t(d[at + 2]) << 8) |
               std::uint32_t(d[at + 3]);
    };
    std::uint32_t w = be32(4), h = be32(8);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) return false;
    width = static_cast<int>(w);
    height = static_cast<int>(h);
    std::size_t pixels = static_cast<std::size_t>(w) * h;
    rgba.assign(pixels * 4, 0);

    std::uint8_t index[64][4] = {};
    std::uint8_t px[4] = {0, 0, 0, 255};
    std::size_t p = 14, end = size - 8;
    int run = 0;
    for (std::size_t i = 0; i < pixels; ++i) {
        if (run > 0) {
            --run;
        } else if (p < end) {
            std::uint8_t b1 = d[p++];
            if (b1 == 0xFE) { // RGB
                if (p + 3 > end) return false;
                px[0] = d[p++];
                px[1] = d[p++];
                px[2] = d[p++];
            } else if (b1 == 0xFF) { // RGBA
                if (p + 4 > end) return false;
                px[0] = d[p++];
                px[1] = d[p++];
                px[2] = d[p++];
                px[3] = d[p++];
            } else if ((b1 & 0xC0) == 0x00) { // INDEX
                for (int c = 0; c < 4; ++c) px[c] = index[b1][c];
            } else if ((b1 & 0xC0) == 0x40) { // DIFF
                px[0] = static_cast<std::uint8_t>(px[0] + ((b1 >> 4) & 3) - 2);
                px[1] = static_cast<std::uint8_t>(px[1] + ((b1 >> 2) & 3) - 2);
                px[2] = static_cast<std::uint8_t>(px[2] + (b1 & 3) - 2);
            } else if ((b1 & 0xC0) == 0x80) { // LUMA
                if (p + 1 > end) return false;
                std::uint8_t b2 = d[p++];
                int vg = (b1 & 0x3F) - 32;
                px[0] = static_cast<std::uint8_t>(px[0] + vg - 8 + ((b2 >> 4) & 0x0F));
                px[1] = static_cast<std::uint8_t>(px[1] + vg);
                px[2] = static_cast<std::uint8_t>(px[2] + vg - 8 + (b2 & 0x0F));
            } else { // RUN
                run = b1 & 0x3F;
            }
            int h6 = (px[0] * 3 + px[1] * 5 + px[2] * 7 + px[3] * 11) % 64;
            for (int c = 0; c < 4; ++c) index[h6][c] = px[c];
        }
        for (int c = 0; c < 4; ++c) rgba[i * 4 + static_cast<std::size_t>(c)] = px[c];
    }
    return true;
}

} // namespace pio
