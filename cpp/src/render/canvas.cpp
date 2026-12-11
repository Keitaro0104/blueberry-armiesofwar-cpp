// render/canvas.cpp — Software canvas + PNG I/O via libpng.
#include "render/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <png.h>

namespace aow {

// --- PNG loading -----------------------------------------------------------
bool Image::loadPng(const std::string& path, std::string& error) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) {
        error = "cannot open " + path;
        return false;
    }
    uint8_t header[8];
    if (std::fread(header, 1, 8, fp) != 8 || png_sig_cmp(header, 0, 8) != 0) {
        std::fclose(fp);
        error = "not a PNG: " + path;
        return false;
    }
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) {
        std::fclose(fp);
        error = "libpng init failed";
        return false;
    }
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, nullptr, nullptr);
        std::fclose(fp);
        error = "libpng init failed";
        return false;
    }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, nullptr);
        std::fclose(fp);
        error = "libpng decode error: " + path;
        return false;
    }
    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);
    int w = png_get_image_width(png, info);
    int h = png_get_image_height(png, info);
    png_byte colorType = png_get_color_type(png, info);
    png_byte bitDepth = png_get_bit_depth(png, info);
    if (bitDepth == 16) png_set_strip_16(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    png_set_bgr(png);  // libpng gives BGR(A); convert to our 0xAARRGGBB below
    png_read_update_info(png, info);
    std::vector<uint8_t> row(static_cast<size_t>(w) * 4);
    width = w;
    height = h;
    pixels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        png_read_row(png, row.data(), nullptr);
        for (int x = 0; x < w; ++x) {
            // After png_set_bgr + add-alpha-filler: bytes are B,G,R,A.
            uint8_t b = row[static_cast<size_t>(x) * 4 + 0];
            uint8_t g = row[static_cast<size_t>(x) * 4 + 1];
            uint8_t r = row[static_cast<size_t>(x) * 4 + 2];
            uint8_t a = row[static_cast<size_t>(x) * 4 + 3];
            pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + x] =
                (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) |
                (static_cast<uint32_t>(g) << 8) | b;
        }
    }
    png_destroy_read_struct(&png, &info, nullptr);
    std::fclose(fp);
    return true;
}

// --- 3x5 bitmap font -------------------------------------------------------
// Each glyph: 5 rows, 3 bits each (bit 2 = left pixel).
namespace {
const uint8_t kGlyphs[][5] = {
    // A-Z
    {0xE, 0x9, 0xF, 0x9, 0x9},  // A 1110 1001 1111 1001 1001
    {0xE, 0x9, 0xE, 0x9, 0xE},  // B
    {0xE, 0x8, 0x8, 0x8, 0xE},  // C
    {0xE, 0x9, 0x9, 0x9, 0xE},  // D
    {0xF, 0x8, 0xE, 0x8, 0xF},  // E
    {0xF, 0x8, 0xE, 0x8, 0x8},  // F
    {0xE, 0x8, 0xB, 0x9, 0xE},  // G
    {0x9, 0x9, 0xF, 0x9, 0x9},  // H
    {0xE, 0x4, 0x4, 0x4, 0xE},  // I
    {0x7, 0x2, 0x2, 0xA, 0x4},  // J
    {0x9, 0xA, 0xC, 0xA, 0x9},  // K
    {0x8, 0x8, 0x8, 0x8, 0xF},  // L
    {0x9, 0xF, 0xF, 0x9, 0x9},  // M
    {0x9, 0xD, 0xB, 0x9, 0x9},  // N
    {0xE, 0x9, 0x9, 0x9, 0xE},  // O
    {0xE, 0x9, 0xE, 0x8, 0x8},  // P
    {0xE, 0x9, 0x9, 0xB, 0xF},  // Q
    {0xE, 0x9, 0xE, 0xA, 0x9},  // R
    {0xF, 0x8, 0xE, 0x1, 0xF},  // S
    {0xF, 0x4, 0x4, 0x4, 0x4},  // T
    {0x9, 0x9, 0x9, 0x9, 0xE},  // U
    {0x9, 0x9, 0x9, 0xA, 0x4},  // V
    {0x9, 0x9, 0xF, 0xF, 0x9},  // W
    {0x9, 0xA, 0x4, 0xA, 0x9},  // X
    {0x9, 0xA, 0x4, 0x4, 0x4},  // Y
    {0xF, 0x2, 0x4, 0x8, 0xF},  // Z
    // 0-9
    {0xE, 0x9, 0xB, 0x9, 0xE},  // 0
    {0x4, 0xC, 0x4, 0x4, 0xE},  // 1
    {0xE, 0x1, 0xE, 0x8, 0xF},  // 2
    {0xE, 0x1, 0x6, 0x1, 0xE},  // 3
    {0x9, 0x9, 0xF, 0x1, 0x1},  // 4
    {0xF, 0x8, 0xE, 0x1, 0xE},  // 5
    {0xE, 0x8, 0xE, 0x9, 0xE},  // 6
    {0xF, 0x1, 0x2, 0x4, 0x4},  // 7
    {0xE, 0x9, 0xE, 0x9, 0xE},  // 8
    {0xE, 0x9, 0xF, 0x1, 0xE},  // 9
};

const uint8_t* glyphFor(char c) {
    if (c >= 'A' && c <= 'Z') return kGlyphs[c - 'A'];
    if (c >= '0' && c <= '9') return kGlyphs[26 + (c - '0')];
    static const uint8_t kDot[5] = {0, 0, 0, 0, 0x4};
    static const uint8_t kComma[5] = {0, 0, 0, 0x4, 0x8};
    static const uint8_t kDash[5] = {0, 0, 0xE, 0, 0};
    static const uint8_t kApos[5] = {0x4, 0x4, 0, 0, 0};
    static const uint8_t kSlash[5] = {0x1, 0x1, 0x2, 0x4, 0x4};
    static const uint8_t kLParen[5] = {0x2, 0x4, 0x4, 0x4, 0x2};
    static const uint8_t kRParen[5] = {0x4, 0x2, 0x2, 0x2, 0x4};
    static const uint8_t kColon[5] = {0, 0x4, 0, 0x4, 0};
    static const uint8_t kBang[5] = {0x4, 0x4, 0x4, 0, 0x4};
    static const uint8_t kQuest[5] = {0xE, 0x1, 0x6, 0, 0x4};
    switch (c) {
        case '.': return kDot;
        case ',': return kComma;
        case '-': return kDash;
        case '\'': return kApos;
        case '/': return kSlash;
        case '(': return kLParen;
        case ')': return kRParen;
        case ':': return kColon;
        case '!': return kBang;
        case '?': return kQuest;
        default: return nullptr;
    }
}
}  // namespace

// --- Canvas ----------------------------------------------------------------

Canvas::Canvas(int width, int height) : width_(width), height_(height) {
    pixels_.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
}

void Canvas::clear(Rgba c) {
    std::fill(pixels_.begin(), pixels_.end(), packRgba(c));
}

void Canvas::setPixel(int x, int y, Rgba c) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    pixels_[static_cast<size_t>(y) * static_cast<size_t>(width_) + x] = packRgba(c);
}

void Canvas::fillRect(int x, int y, int w, int h, Rgba c) {
    int x0 = std::max(x, 0), y0 = std::max(y, 0);
    int x1 = std::min(x + w, width_), y1 = std::min(y + h, height_);
    uint32_t p = packRgba(c);
    for (int yy = y0; yy < y1; ++yy) {
        uint32_t* row = &pixels_[static_cast<size_t>(yy) * static_cast<size_t>(width_)];
        for (int xx = x0; xx < x1; ++xx) row[xx] = p;
    }
}

void Canvas::drawRect(int x, int y, int w, int h, Rgba c) {
    fillRect(x, y, w, 1, c);
    fillRect(x, y + h - 1, w, 1, c);
    fillRect(x, y, 1, h, c);
    fillRect(x + w - 1, y, 1, h, c);
}

void Canvas::drawLine(int x0, int y0, int x1, int y1, Rgba c) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        setPixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void Canvas::fillCircle(int cx, int cy, int r, Rgba c) {
    for (int y = -r; y <= r; ++y) {
        int half = static_cast<int>(std::sqrt(static_cast<double>(r * r - y * y)));
        for (int x = -half; x <= half; ++x) setPixel(cx + x, cy + y, c);
    }
}

void Canvas::drawCircle(int cx, int cy, int r, Rgba c) {
    for (int a = 0; a < 360; ++a) {
        double rad = a * 3.141592653589793 / 180.0;
        setPixel(cx + static_cast<int>(std::round(r * std::cos(rad))),
                 cy + static_cast<int>(std::round(r * std::sin(rad))), c);
    }
}

void Canvas::blit(const Image& img, int dx, int dy, int dw, int dh) {
    if (!img.valid() || dw <= 0 || dh <= 0) return;
    for (int y = 0; y < dh; ++y) {
        int sy = y * img.height / dh;
        int ty = dy + y;
        if (ty < 0 || ty >= height_) continue;
        for (int x = 0; x < dw; ++x) {
            int sx = x * img.width / dw;
            int tx = dx + x;
            if (tx < 0 || tx >= width_) continue;
            uint32_t p = img.pixels[static_cast<size_t>(sy) * static_cast<size_t>(img.width) + sx];
            uint8_t alpha = static_cast<uint8_t>((p >> 24) & 0xFF);
            if (alpha == 0) continue;
            if (alpha == 255) {
                pixels_[static_cast<size_t>(ty) * static_cast<size_t>(width_) + tx] = p;
            } else {
                // Simple source-over blend.
                uint32_t dst = pixels_[static_cast<size_t>(ty) * static_cast<size_t>(width_) + tx];
                uint8_t dr = static_cast<uint8_t>((dst >> 16) & 0xFF);
                uint8_t dg = static_cast<uint8_t>((dst >> 8) & 0xFF);
                uint8_t db = static_cast<uint8_t>(dst & 0xFF);
                uint8_t sr = static_cast<uint8_t>((p >> 16) & 0xFF);
                uint8_t sg = static_cast<uint8_t>((p >> 8) & 0xFF);
                uint8_t sb = static_cast<uint8_t>(p & 0xFF);
                uint8_t r = static_cast<uint8_t>((sr * alpha + dr * (255 - alpha)) / 255);
                uint8_t g = static_cast<uint8_t>((sg * alpha + dg * (255 - alpha)) / 255);
                uint8_t b = static_cast<uint8_t>((sb * alpha + db * (255 - alpha)) / 255);
                pixels_[static_cast<size_t>(ty) * static_cast<size_t>(width_) + tx] =
                    (0xFFu << 24) | (static_cast<uint32_t>(r) << 16) |
                    (static_cast<uint32_t>(g) << 8) | b;
            }
        }
    }
}

int Canvas::textWidth(const std::string& text, int scale) const {
    return static_cast<int>(text.size()) * 4 * scale;
}

void Canvas::drawText(const std::string& text, int x, int y, int scale, Rgba c) {
    int cx = x;
    for (char ch : text) {
        char up = ch;
        if (up >= 'a' && up <= 'z') up = static_cast<char>(up - 'a' + 'A');
        if (up == ' ') {
            cx += 4 * scale;
            continue;
        }
        const uint8_t* g = glyphFor(up);
        if (g) {
            for (int row = 0; row < 5; ++row) {
                for (int col = 0; col < 3; ++col) {
                    if (g[row] & (1 << (2 - col))) {
                        fillRect(cx + col * scale, y + row * scale, scale, scale, c);
                    }
                }
            }
        }
        cx += 4 * scale;
    }
}

bool Canvas::savePng(const std::string& path, std::string& error) const {
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) {
        error = "cannot open for writing: " + path;
        return false;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) {
        std::fclose(fp);
        error = "libpng init failed";
        return false;
    }
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_write_struct(&png, nullptr);
        std::fclose(fp);
        error = "libpng init failed";
        return false;
    }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        std::fclose(fp);
        error = "libpng write error: " + path;
        return false;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, static_cast<png_uint_32>(width_), static_cast<png_uint_32>(height_),
                 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    std::vector<uint8_t> row(static_cast<size_t>(width_) * 4);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            uint32_t p = pixels_[static_cast<size_t>(y) * static_cast<size_t>(width_) + x];
            row[static_cast<size_t>(x) * 4 + 0] = static_cast<uint8_t>((p >> 16) & 0xFF);
            row[static_cast<size_t>(x) * 4 + 1] = static_cast<uint8_t>((p >> 8) & 0xFF);
            row[static_cast<size_t>(x) * 4 + 2] = static_cast<uint8_t>(p & 0xFF);
            row[static_cast<size_t>(x) * 4 + 3] = static_cast<uint8_t>((p >> 24) & 0xFF);
        }
        png_write_row(png, row.data());
    }
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
    return true;
}

}  // namespace aow
