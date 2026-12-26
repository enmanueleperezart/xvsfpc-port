// SPDX-License-Identifier: GPL-3.0-only
// Part of cps2recomp (a change to it: a home console's menus round an arcade game).
//
// The letters of the console menus (port/console.h, and the colour editor's panel when they are on): the game's own,
// from its graphics ROMs, in colours like its own.
#pragma once

#include "console.h"
#include "game.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cps2recomp::letters {

// The letters' colours: a ramp from light to dark (the pens of the small letters, 0-5; of the large, 8-13 and 0), then
// the shadow. The first is the game's own for its texts and rankings; the blues are those of its title.
struct Ink {
    uint32_t ramp[6], shadow;
};
constexpr uint32_t Rgb(uint32_t c) {
    return ((c >> 16) & 0xFF) | (c & 0xFF00) | ((c & 0xFF) << 16);
}
enum { kText, kGold, kChosen, kBlue, kYellow, kGrey };
inline constexpr Ink kInks[] = {
    {{0xFFFFFF, 0xFFFFDD, 0xFFEEAA, 0xFFDD77, 0xFFBB44, 0xFF9911}, 0x442299},
    {{0xFFFF99, 0xFFEE00, 0xFFCC00, 0xFFAA00, 0xFF8811, 0xDD6622}, 0x442299},
    {{0xFFFFFF, 0xDDFFFF, 0xAAFFFF, 0x66FFFF, 0x22FFFF, 0x22DDDD}, 0x3300AA},
    {{0x55DDFF, 0x33BBFF, 0x1199FF, 0x0088FF, 0x0077FF, 0x0055FF}, 0x220077},
    {{0xFFFF99, 0xFFFF00, 0xFFEE00, 0xFFDD00, 0xFFCC00, 0xFFAA00}, 0x442299},
    {{0xBBBBBB, 0xAAAAAA, 0x999999, 0x888888, 0x777777, 0x666666}, 0x220055},
};

struct Canvas {
    uint32_t *pixels;
    int width, height, left; // (left: where the board's own columns begin)

    void Set(int x, int y, uint32_t colour) const {
        x += left;
        if (x >= 0 && x < width && y >= 0 && y < height) {
            pixels[static_cast<size_t>(y) * width + x] = Rgb(colour) | 0xFF000000u;
        }
    }
    // (a stretch of the picture itself, not of the board's columns)
    void Fill(int x, int y, int w, int h, uint32_t colour) const {
        for (int row = std::max(y, 0); row < std::min(y + h, height); row++) {
            for (int column = std::max(x, 0); column < std::min(x + w, width); column++) {
                pixels[static_cast<size_t>(row) * width + column] = Rgb(colour) | 0xFF000000u;
            }
        }
    }
    void Dim(int x, int y, int w, int h, int percent) const {
        const uint32_t part = static_cast<uint32_t>(percent * 256 / 100);
        for (int row = std::max(y, 0); row < std::min(y + h, height); row++) {
            for (int column = std::max(x, 0); column < std::min(x + w, width); column++) {
                uint32_t &p = pixels[static_cast<size_t>(row) * width + column];
                p = (((p & 0xFF00FF) * part >> 8) & 0xFF00FF) | (((p & 0x00FF00) * part >> 8) & 0x00FF00) | (p & 0xFF000000u);
            }
        }
    }
    void Dim(int percent) const { // (what is left of the picture)
        const uint32_t part = static_cast<uint32_t>(percent * 256 / 100);
        for (size_t n = 0; n < static_cast<size_t>(width) * height; n++) {
            const uint32_t p = pixels[n];
            pixels[n] = (((p & 0xFF00FF) * part >> 8) & 0xFF00FF) | (((p & 0x00FF00) * part >> 8) & 0x00FF00) | (p & 0xFF000000u);
        }
    }
};

// A letter from the graphics ROMs (a 16x16 tile, a bit plane a byte: video/video.cpp)
inline void Letter(const Canvas &canvas, const std::vector<uint8_t> &graphics, int x, int y, int font, char c, int ink) {
    const uint32_t tile = TheGame().console->glyph(font, c);
    if (!tile || (static_cast<size_t>(tile) + 1) * 128 > graphics.size()) {
        return;
    }
    const uint8_t *data = &graphics[static_cast<size_t>(tile) * 128];
    const int size = font == 0 ? 8 : 16;
    for (int row = 0; row < size; row++) {
        for (int column = 0; column < size; column++) {
            const uint8_t *part = data + row * 8 + (column >> 3) * 4;
            const int s = 7 - (column & 7);
            const int pen = ((part[0] >> s) & 1) | (((part[1] >> s) & 1) << 1) | (((part[2] >> s) & 1) << 2) | (((part[3] >> s) & 1) << 3);
            if (pen == 15) {
                continue;
            }
            const Ink &colours = kInks[ink];
            const bool shadow = font == 0 ? pen >= 6 : pen == 7;
            canvas.Set(x + column, y + row, shadow ? colours.shadow : colours.ramp[std::min(font == 0 ? pen : pen & 7, 5)]);
        }
    }
}
inline int Width(int font, const std::string &text) {
    return static_cast<int>(text.size()) * (font == 0 ? 8 : 16);
}
inline void Text(const Canvas &canvas, const std::vector<uint8_t> &graphics, int x, int y, int font, const std::string &text, int ink) {
    for (const char c : text) {
        Letter(canvas, graphics, x, y, font, c, ink);
        x += font == 0 ? 8 : 16;
    }
}
inline void Middle(const Canvas &canvas, const std::vector<uint8_t> &graphics, int y, int font, const std::string &text, int ink) {
    Text(canvas, graphics, (384 - Width(font, text)) / 2, y, font, text, ink);
}
// (the game's letters have no star: this one)
inline void Star(const Canvas &canvas, int x, int y, int ink) {
    static constexpr uint8_t kStar[8] = {0b00010000, 0b00010000, 0b01111100, 0b00111000, 0b00111000, 0b01101100, 0b01000100, 0};
    for (int row = 0; row < 8; row++) {
        for (int column = 0; column < 8; column++) {
            if ((kStar[row] >> (7 - column)) & 1) {
                canvas.Set(x + column + 1, y + row + 1, kInks[ink].shadow);
            }
        }
    }
    for (int row = 0; row < 8; row++) {
        for (int column = 0; column < 8; column++) {
            if ((kStar[row] >> (7 - column)) & 1) {
                canvas.Set(x + column, y + row, kInks[ink].ramp[std::min(row, 5)]);
            }
        }
    }
}

} // namespace cps2recomp::letters
