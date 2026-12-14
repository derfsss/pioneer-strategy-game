// Drawing and input come from tabletop-kit (bitmap fonts, shapes, buttons,
// textures from assets/); the game draws on a fixed 1280x720 layout that the
// window scales to fit.
#pragma once
#include "tabletop/ui/qoi.hpp"
#include "tabletop/ui/render.hpp"

namespace pio {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;

using tabletop::Color;
using tabletop::Font;
using tabletop::Input;
using tabletop::qoiDecode;
using tabletop::Renderer;
using tabletop::TextRun;

} // namespace pio
