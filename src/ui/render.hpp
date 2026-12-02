// Drawing helpers over SDL3's 2D renderer: textures from assets/, bitmap
// fonts, filled shapes, and a tiny immediate-mode input state for buttons.
#pragma once
#include <SDL3/SDL.h>

#include <map>
#include <string>
#include <vector>

namespace pio {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;

struct Color {
    Uint8 r, g, b, a = 255;
};

enum class Font { Small, Normal, Big };

struct Input {
    float mx = 0, my = 0;
    bool click = false;      // left button pressed this frame
    bool rclick = false;
    bool down = false;
    float wheel = 0;
    std::string typed;       // text typed this frame
    bool backspace = false, enter = false, escape = false;
    SDL_Keycode key = 0;     // last key pressed this frame
    bool in(float x, float y, float w, float h) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
};

class Renderer {
public:
    bool init(SDL_Renderer* r, const std::string& assetRoot);
    // After the SDL renderer was replaced (its textures went with the old one):
    // forget them and load again on the new one.
    bool reset(SDL_Renderer* r) {
        cache_.clear();
        for (FontData& f : fonts_) f.tex = nullptr;
        return init(r, root_);
    }
    SDL_Renderer* sdl() const { return r_; }

    // Textures by asset name ("hex_forest"); nullptr if missing.
    SDL_Texture* tex(const std::string& name);
    void image(const std::string& name, float x, float y, float w = -1, float h = -1, Color tint = {255, 255, 255},
               float alpha = 1.0f);

    float textWidth(const std::string& s, Font f = Font::Normal) const;
    float lineHeight(Font f = Font::Normal) const;
    void text(const std::string& s, float x, float y, Color c, Font f = Font::Normal);
    void textCentered(const std::string& s, float cx, float y, Color c, Font f = Font::Normal);
    // Word-wraps into width w; returns the height used.
    float textWrapped(const std::string& s, float x, float y, float w, Color c, Font f = Font::Small, bool draw = true);

    void fillRect(float x, float y, float w, float h, Color c);
    void rect(float x, float y, float w, float h, Color c);
    void panel(float x, float y, float w, float h, Color fill, Color edge);
    void line(float x0, float y0, float x1, float y1, float thick, Color c);
    void circle(float cx, float cy, float rad, Color c);
    void ring(float cx, float cy, float rad, float thick, Color c);
    void polygon(const std::vector<SDL_FPoint>& pts, Color c); // convex, filled
    void polyline(const std::vector<SDL_FPoint>& pts, float thick, Color c, bool closed = true);

    // Immediate-mode button. Returns true when clicked.
    bool button(const Input& in, float x, float y, float w, float h, const std::string& label, bool enabled = true,
                bool selected = false, Font f = Font::Normal);
    // True once after any button was clicked (for the click sound).
    void markClicked() { clicked_ = true; }
    bool takeClicked() {
        bool c = clicked_;
        clicked_ = false;
        return c;
    }

private:
    struct Glyph {
        int x = 0, y = 0, w = 0, h = 0, xoff = 0, yoff = 0, adv = 0;
    };
    struct FontData {
        SDL_Texture* tex = nullptr;
        int lineHeight = 0, ascent = 0;
        Glyph glyphs[128];
    };
    bool loadFont(FontData& f, const std::string& name);
    const FontData& font(Font f) const { return fonts_[static_cast<int>(f)]; }

    SDL_Renderer* r_ = nullptr;
    std::string root_;
    std::map<std::string, SDL_Texture*> cache_;
    FontData fonts_[3];
    bool clicked_ = false;
};

} // namespace pio
