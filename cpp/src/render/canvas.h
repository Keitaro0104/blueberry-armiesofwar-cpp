// render/canvas.h — Software pixel canvas + PNG load/save (libpng).
//
// The foundation renderer draws into an RGBA pixel buffer and writes a
// PNG file. The SDL2 app (main_sdl.cpp) uploads the same buffer as a
// texture, so there is exactly ONE scene renderer (map_view.cpp) for both
// the headless screenshot and the interactive window.
//
// Text uses a tiny 3x5 bitmap font (A-Z, 0-9, space and . , - ' / ( ) :
// ! ?). It is a schematic font for labels and badges — the original's
// custom glyph font (a.java) is not decoded yet (Fase 2b).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace aow {

struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 255;
};

inline uint32_t packRgba(Rgba c) {
    return (static_cast<uint32_t>(c.a) << 24) | (static_cast<uint32_t>(c.r) << 16) |
           (static_cast<uint32_t>(c.g) << 8) | static_cast<uint32_t>(c.b);
}
inline Rgba unpackRgba(uint32_t p) {
    return Rgba{static_cast<uint8_t>((p >> 16) & 0xFF),
                static_cast<uint8_t>((p >> 8) & 0xFF),
                static_cast<uint8_t>(p & 0xFF),
                static_cast<uint8_t>((p >> 24) & 0xFF)};
}
// 0xRRGGBB literal -> Rgba.
inline Rgba rgb(uint32_t hex) {
    return Rgba{static_cast<uint8_t>((hex >> 16) & 0xFF),
                static_cast<uint8_t>((hex >> 8) & 0xFF),
                static_cast<uint8_t>(hex & 0xFF), 255};
}

struct Image {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // 0xAARRGGBB, row-major
    bool loadPng(const std::string& path, std::string& error);
    bool valid() const { return width > 0 && height > 0; }
};

class Canvas {
   public:
    Canvas(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    const uint32_t* pixels() const { return pixels_.data(); }

    void clear(Rgba c);
    void setPixel(int x, int y, Rgba c);
    void fillRect(int x, int y, int w, int h, Rgba c);
    void drawRect(int x, int y, int w, int h, Rgba c);  // 1px outline
    void drawLine(int x0, int y0, int x1, int y1, Rgba c);
    void fillCircle(int cx, int cy, int r, Rgba c);
    void drawCircle(int cx, int cy, int r, Rgba c);
    // Scaled blit (nearest neighbour). Clipped to the canvas.
    void blit(const Image& img, int dx, int dy, int dw, int dh);
    // 3x5 bitmap font. Uppercase only (input is uppercased). scale >= 1.
    void drawText(const std::string& text, int x, int y, int scale, Rgba c);
    int textWidth(const std::string& text, int scale) const;

    bool savePng(const std::string& path, std::string& error) const;

   private:
    int width_, height_;
    std::vector<uint32_t> pixels_;
};

}  // namespace aow
