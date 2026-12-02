#include "ui/render.hpp"

#include <cmath>
#include <sstream>

#include "ui/qoi.hpp"

namespace pio {

namespace {
SDL_FColor fc(Color c) { return SDL_FColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f}; }

std::string readFile(const std::string& path) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) return {};
    std::string s(static_cast<const char*>(data), size);
    SDL_free(data);
    return s;
}
} // namespace

bool Renderer::init(SDL_Renderer* r, const std::string& assetRoot) {
    r_ = r;
    root_ = assetRoot;
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    bool ok = loadFont(fonts_[0], "font14");
    ok = loadFont(fonts_[1], "font18") && ok;
    ok = loadFont(fonts_[2], "font28b") && ok;
    return ok;
}

SDL_Texture* Renderer::tex(const std::string& name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return it->second;
    SDL_Texture* t = nullptr;
    std::string data = readFile(root_ + name + ".qoi");
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!data.empty() &&
        qoiDecode(reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), w, h, rgba)) {
        // SDL_PIXELFORMAT_RGBA32 means R,G,B,A in byte order on every CPU
        // (it is ABGR8888 on little-endian and RGBA8888 on big-endian PowerPC).
        SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, rgba.data(), w * 4);
        if (s) {
            t = SDL_CreateTextureFromSurface(r_, s);
            SDL_DestroySurface(s);
        }
        if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    } else {
        SDL_Log("Missing or bad asset: %s%s.qoi", root_.c_str(), name.c_str());
    }
    cache_[name] = t;
    return t;
}

void Renderer::image(const std::string& name, float x, float y, float w, float h, Color tint, float alpha) {
    SDL_Texture* t = tex(name);
    if (!t) return;
    float tw = 0, th = 0;
    SDL_GetTextureSize(t, &tw, &th);
    SDL_FRect d{x, y, w < 0 ? tw : w, h < 0 ? th : h};
    SDL_SetTextureColorMod(t, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaModFloat(t, alpha);
    SDL_RenderTexture(r_, t, nullptr, &d);
}

bool Renderer::loadFont(FontData& f, const std::string& name) {
    f.tex = tex(name);
    std::istringstream in(readFile(root_ + name + ".txt"));
    std::string w1, w2;
    if (!(in >> w1 >> f.lineHeight >> w2 >> f.ascent)) {
        SDL_Log("Bad font metrics: %s", name.c_str());
        f.lineHeight = 16;
        return false;
    }
    int code;
    Glyph g;
    while (in >> code >> g.x >> g.y >> g.w >> g.h >> g.xoff >> g.yoff >> g.adv)
        if (code >= 0 && code < 128) f.glyphs[code] = g;
    return f.tex != nullptr;
}

float Renderer::lineHeight(Font f) const { return static_cast<float>(font(f).lineHeight); }

float Renderer::textWidth(const std::string& s, Font f) const {
    const FontData& fd = font(f);
    float w = 0;
    for (unsigned char c : s)
        if (c < 128) w += static_cast<float>(fd.glyphs[c].adv);
    return w;
}

void Renderer::text(const std::string& s, float x, float y, Color c, Font f) {
    const FontData& fd = font(f);
    if (!fd.tex) {
        SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
        SDL_RenderDebugText(r_, x, y, s.c_str());
        return;
    }
    SDL_SetTextureColorMod(fd.tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(fd.tex, c.a);
    float px = std::floor(x), py = std::floor(y);
    for (unsigned char ch : s) {
        if (ch >= 128) continue;
        const Glyph& g = fd.glyphs[ch];
        if (g.w > 0 && g.h > 0) {
            SDL_FRect src{float(g.x), float(g.y), float(g.w), float(g.h)};
            SDL_FRect dst{px + g.xoff, py + g.yoff, float(g.w), float(g.h)};
            SDL_RenderTexture(r_, fd.tex, &src, &dst);
        }
        px += static_cast<float>(g.adv);
    }
}

void Renderer::textCentered(const std::string& s, float cx, float y, Color c, Font f) {
    text(s, cx - textWidth(s, f) / 2, y, c, f);
}

float Renderer::textWrapped(const std::string& s, float x, float y, float w, Color c, Font f, bool draw) {
    float lh = lineHeight(f), cy = y;
    std::string lineStr, word;
    auto flush = [&]() {
        if (draw) text(lineStr, x, cy, c, f);
        cy += lh;
        lineStr.clear();
    };
    std::istringstream in(s);
    std::string para;
    while (std::getline(in, para)) {
        std::istringstream ws(para);
        bool any = false;
        while (ws >> word) {
            std::string trial = lineStr.empty() ? word : lineStr + " " + word;
            if (!lineStr.empty() && textWidth(trial, f) > w) flush();
            lineStr = lineStr.empty() ? word : lineStr + " " + word;
            any = true;
        }
        if (any || para.empty()) flush();
    }
    return cy - y;
}

void Renderer::fillRect(float x, float y, float w, float h, Color c) {
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_FRect rc{x, y, w, h};
    SDL_RenderFillRect(r_, &rc);
}

void Renderer::rect(float x, float y, float w, float h, Color c) {
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_FRect rc{x, y, w, h};
    SDL_RenderRect(r_, &rc);
}

void Renderer::panel(float x, float y, float w, float h, Color fill, Color edge) {
    fillRect(x, y, w, h, fill);
    rect(x, y, w, h, edge);
    rect(x + 1, y + 1, w - 2, h - 2, Color{edge.r, edge.g, edge.b, static_cast<Uint8>(edge.a / 3)});
}

void Renderer::line(float x0, float y0, float x1, float y1, float thick, Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = -dy / len * thick * 0.5f, ny = dx / len * thick * 0.5f;
    SDL_Vertex v[4];
    SDL_FColor col = fc(c);
    v[0] = {{x0 + nx, y0 + ny}, col, {0, 0}};
    v[1] = {{x1 + nx, y1 + ny}, col, {0, 0}};
    v[2] = {{x1 - nx, y1 - ny}, col, {0, 0}};
    v[3] = {{x0 - nx, y0 - ny}, col, {0, 0}};
    int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
}

void Renderer::circle(float cx, float cy, float rad, Color c) {
    constexpr int N = 28;
    SDL_Vertex v[N + 1];
    int idx[N * 3];
    SDL_FColor col = fc(c);
    v[0] = {{cx, cy}, col, {0, 0}};
    for (int i = 0; i < N; ++i) {
        float a = 6.2831853f * i / N;
        v[i + 1] = {{cx + std::cos(a) * rad, cy + std::sin(a) * rad}, col, {0, 0}};
        idx[i * 3] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = (i + 1) % N + 1;
    }
    SDL_RenderGeometry(r_, nullptr, v, N + 1, idx, N * 3);
}

void Renderer::ring(float cx, float cy, float rad, float thick, Color c) {
    constexpr int N = 28;
    std::vector<SDL_FPoint> pts;
    for (int i = 0; i < N; ++i) {
        float a = 6.2831853f * i / N;
        pts.push_back({cx + std::cos(a) * rad, cy + std::sin(a) * rad});
    }
    polyline(pts, thick, c, true);
}

void Renderer::polygon(const std::vector<SDL_FPoint>& pts, Color c) {
    if (pts.size() < 3) return;
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    SDL_FColor col = fc(c);
    for (auto p : pts) v.push_back({p, col, {0, 0}});
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        idx.push_back(0);
        idx.push_back(static_cast<int>(i));
        idx.push_back(static_cast<int>(i + 1));
    }
    SDL_RenderGeometry(r_, nullptr, v.data(), static_cast<int>(v.size()), idx.data(), static_cast<int>(idx.size()));
}

void Renderer::polyline(const std::vector<SDL_FPoint>& pts, float thick, Color c, bool closed) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) line(pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, thick, c);
    if (closed && pts.size() > 2) line(pts.back().x, pts.back().y, pts[0].x, pts[0].y, thick, c);
}

bool Renderer::button(const Input& in, float x, float y, float w, float h, const std::string& label, bool enabled,
                      bool selected, Font f) {
    bool hover = enabled && in.in(x, y, w, h);
    Color fill = !enabled ? Color{70, 66, 60, 200}
                 : selected ? Color{196, 140, 52}
                 : hover ? Color{120, 92, 58}
                 : Color{92, 70, 46};
    Color edge = enabled ? Color{230, 200, 140} : Color{120, 110, 100};
    panel(x, y, w, h, fill, edge);
    Color tc = enabled ? Color{255, 246, 225} : Color{150, 142, 130};
    textCentered(label, x + w / 2, y + (h - lineHeight(f)) / 2, tc, f);
    if (hover && in.click) clicked_ = true;
    return hover && in.click;
}

} // namespace pio
