// SPDX-License-Identifier: GPL-3.0-only
// The icon made from the player's own ROM set (rom_icon.h).
#include "rom_icon.h"
#include "rom_icon_recipe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <zlib.h>

namespace port {

namespace {

    using namespace rom_icon;
    constexpr int kSize = RomIcon::kSize, kCell = 8, kCells = kSize / kCell; // (drawn as pixel art, 128 x 128 cells)
    constexpr uint32_t kInk = 0xFF240A14, kSeam = 0xFFD0F0FF;
    constexpr int kScreenWidth = 384, kScreenHeight = 224;
    constexpr double kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    using Picture = std::vector<uint32_t>;

    uint32_t Opaque(uint32_t rgb) { // (0xRRGGBB, as the recipe has them)
        return 0xFF000000u | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | (rgb >> 16);
    }
    double Bayer(int x, int y) { return kBayer[y & 3][x & 3] / 16; }

    // The rays behind the portrait, in steps of a ramp with an ordered dither
    uint32_t Backdrop(const uint32_t *ramp, double more, int cx, int cy) {
        const double x = cx + .5 - 64, y = cy + .5 - 58, d = std::hypot(x, y);
        const double ray = std::sin(std::atan2(y, x) * 11 + .6) > .25 ? .75 * std::clamp((d - 26) / 40, 0., 1.) : 0;
        const double dither = std::nearbyint((Bayer(cx, cy) - .5) * 1.2 * 10) / 10 * .55;
        return Opaque(ramp[std::clamp(static_cast<int>(std::floor(kRamp - 1.2 + more - d / 15 + ray + dither)), 0, kRamp - 1)]);
    }
    bool Inside(int cx, int cy, double in, double r) { // (a square with round corners, `in` cells from the edge)
        const double a = std::max(std::abs(cx + .5 - 64) - (64 - in - r), 0.), b = std::max(std::abs(cy + .5 - 64) - (64 - in - r), 0.);
        return std::hypot(a, b) <= r;
    }

    // The set's data the recipe uses, summed (FNV-1a), and drawn on a screen of its own: 0 where there is nothing
    struct Reader {
        const std::vector<uint8_t> &program, &graphics;
        uint32_t sum = 2166136261u;
        bool good = true;

        void Add(uint32_t v) { sum = (sum ^ v) * 16777619u; }
        void Palette(uint32_t address, uint32_t *out) {
            if (address + 32 > program.size()) {
                good = false;
                return;
            }
            for (int i = 0; i < 16; i++) {
                const uint32_t c = static_cast<uint32_t>(program[address + i * 2] << 8 | program[address + i * 2 + 1]);
                Add(c);
                out[i] = 0xFF000000u | (c & 15) * 0x11 << 16 | (c >> 4 & 15) * 0x11 << 8 | (c >> 8 & 15) * 0x11;
            }
        }
        void Draw(const Tile &t, const uint32_t *colours, Picture &screen) {
            for (int row = 0; row < t.h; row++) {
                for (int column = 0; column < t.w; column++) {
                    const int cx = t.flip & 1 ? t.w - 1 - column : column, cy = t.flip & 2 ? t.h - 1 - row : row;
                    const uint32_t line = (t.tile + 16u * static_cast<uint32_t>(cy)) & 0xFFFF;
                    const size_t at = ((t.tile & ~0xFFFFu) | (line & 0xFFF0) | ((line + static_cast<uint32_t>(cx)) & 15)) * size_t{128};
                    if (at + 128 > graphics.size()) {
                        good = false;
                        return;
                    }
                    for (int y = 0; y < 16; y++) {
                        for (int x = 0; x < 16; x++) {
                            const uint8_t *planes = &graphics[at + static_cast<size_t>(y * 8 + (x >> 3) * 4)];
                            uint32_t pen = 0;
                            for (int p = 0; p < 4; p++) {
                                pen |= static_cast<uint32_t>(planes[p] >> (7 - (x & 7)) & 1) << p;
                            }
                            Add(pen);
                            const int px = t.x + column * 16 + (t.flip & 1 ? 15 - x : x), py = t.y + row * 16 + (t.flip & 2 ? 15 - y : y);
                            if (pen != 15 && px >= 0 && px < kScreenWidth && py >= 0 && py < kScreenHeight) {
                                screen[static_cast<size_t>(py * kScreenWidth + px)] = colours[pen];
                            }
                        }
                    }
                }
            }
        }
    };

    // Marvel Super Heroes: the web behind Spider-Man starts 8 lines down, where the screen's frame hid it: on up to
    // the edge, along its own slope
    void LengthenWeb(Picture &s) {
        const auto grey = [](uint32_t c) {
            const int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;
            return c && std::max({r, g, b}) - std::min({r, g, b}) < 45;
        };
        const Picture was = s;
        for (int y = 0; y < 8; y++) {
            for (int x = 131; x < 176; x++) {
                const uint32_t c = was[static_cast<size_t>((y + 8) * kScreenWidth + x)];
                uint32_t &to = s[static_cast<size_t>(y * kScreenWidth + x - 8)];
                if (grey(c) && !to && !(y >= 4 && x - 8 < 128)) { // (not the line of the back's outline)
                    to = c;
                }
            }
        }
    }

    // -1: the left half; 1: the right one; 0: the light line between them, 2: its outline (one portrait: all left)
    int Side(int cx, int cy) {
        if (kSeamTop < 0) {
            return -1;
        }
        const double off = cx * 8 + 4 - (kSeamTop + (kSeamBottom - kSeamTop) * (cy * 8 + 4) / 1024.);
        return std::abs(off) <= 14 ? 0 : std::abs(off) <= 22 ? 2 : off < 0 ? -1 : 1;
    }

    // A portrait on the picture, with an outline of a pixel of its own
    void Place(const Portrait &p, const Picture &screen, Picture &out) {
        const int w = p.right - p.left, h = p.bottom - p.top;
        const int wide = static_cast<int>(std::lround(w * p.scale)), high = static_cast<int>(std::lround(h * p.scale));
        const auto at = [&](int x, int y) -> uint32_t {
            x -= p.x, y -= p.y;
            if (x < 0 || y < 0 || x >= wide || y >= high || x + p.x >= kSize || y + p.y >= kSize || x + p.x < 0 || y + p.y < 0) {
                return 0;
            }
            int sx = static_cast<int>((x + .5) * w / wide), sy = static_cast<int>((y + .5) * h / high);
            if (p.turned) {
                sx = w - 1 - sx, sy = h - 1 - sy;
            }
            return screen[static_cast<size_t>((p.top + sy) * kScreenWidth + p.left + sx)];
        };
        const int line = std::max(3, static_cast<int>(p.scale));
        for (int y = 0; y < kSize; y++) {
            for (int x = 0; x < kSize; x++) {
                if (kSeamTop >= 0 && Side(x / kCell, y / kCell) != p.side) {
                    continue;
                }
                if (const uint32_t c = at(x, y)) {
                    out[static_cast<size_t>(y * kSize + x)] = c;
                } else if (at(x - line, y) || at(x + line, y) || at(x, y - line) || at(x, y + line)) {
                    out[static_cast<size_t>(y * kSize + x)] = kInk;
                }
            }
        }
    }

    RomIcon &Made() {
        static RomIcon icon;
        return icon;
    }

    // Any size by area, the colours weighed by their opacity
    Picture Shrink(const Picture &from, int n, int m) {
        Picture out(static_cast<size_t>(m) * m);
        const double step = static_cast<double>(n) / m;
        for (int y = 0; y < m; y++) {
            for (int x = 0; x < m; x++) {
                double r = 0, g = 0, b = 0, a = 0, all = 0;
                const double x0 = x * step, x1 = x0 + step, y0 = y * step, y1 = y0 + step;
                for (int v = static_cast<int>(y0); v < n && v < y1; v++) {
                    const double wy = std::min<double>(v + 1, y1) - std::max<double>(v, y0);
                    for (int u = static_cast<int>(x0); u < n && u < x1; u++) {
                        const double weight = wy * (std::min<double>(u + 1, x1) - std::max<double>(u, x0));
                        const uint32_t c = from[static_cast<size_t>(v) * n + u];
                        const double opacity = weight * (c >> 24);
                        r += opacity * (c & 255), g += opacity * (c >> 8 & 255), b += opacity * (c >> 16 & 255), a += opacity, all += weight;
                    }
                }
                if (a > 0) {
                    out[static_cast<size_t>(y) * m + x] = static_cast<uint32_t>(std::lround(a / all)) << 24 | static_cast<uint32_t>(std::lround(b / a)) << 16 |
                                                          static_cast<uint32_t>(std::lround(g / a)) << 8 | static_cast<uint32_t>(std::lround(r / a));
                }
            }
        }
        return out;
    }

    // macOS's icons: 832 of the 1024, over a soft shadow
    Picture WithMargin(const Picture &full) {
        constexpr int kInner = 832, kEdge = (kSize - kInner) / 2, kDrop = 12, kSoft = 12;
        const Picture inner = Shrink(full, kSize, kInner);
        std::vector<float> shade(static_cast<size_t>(kSize) * kSize), other(shade.size());
        for (int y = 0; y < kInner; y++) {
            for (int x = 0; x < kInner; x++) {
                shade[static_cast<size_t>(y + kEdge + kDrop) * kSize + x + kEdge] = .3f * static_cast<float>(inner[static_cast<size_t>(y) * kInner + x] >> 24);
            }
        }
        for (int pass = 0; pass < 6; pass++) { // (three times a box, each way)
            for (int y = 0; y < kSize; y++) {
                const auto at = [&](int i) { return i < 0 || i >= kSize ? 0.f : shade[static_cast<size_t>(y) * kSize + i]; };
                float sum = 0;
                for (int i = -kSoft; i < kSoft; i++) {
                    sum += at(i);
                }
                for (int x = 0; x < kSize; x++) {
                    sum += at(x + kSoft);
                    other[static_cast<size_t>(x) * kSize + y] = std::max(sum, 0.f) / (2 * kSoft + 1); // (turned: the next pass is the other way)
                    sum -= at(x - kSoft);
                }
            }
            shade.swap(other);
        }
        Picture out(shade.size());
        for (int y = 0; y < kSize; y++) {
            for (int x = 0; x < kSize; x++) {
                const size_t i = static_cast<size_t>(y) * kSize + x;
                const int u = x - kEdge, v = y - kEdge;
                const uint32_t c = u >= 0 && v >= 0 && u < kInner && v < kInner ? inner[static_cast<size_t>(v) * kInner + u] : 0;
                const double a = (c >> 24) / 255., under = shade[i] / 255. * (1 - a), all = a + under;
                if (all > 0) {
                    const auto part = [&](int shift) { return static_cast<uint32_t>(std::lround((c >> shift & 255) * a / all)) << shift; };
                    out[i] = static_cast<uint32_t>(std::lround(all * 255)) << 24 | part(16) | part(8) | part(0);
                }
            }
        }
        return out;
    }

    void Put32(std::vector<uint8_t> &out, uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            out.push_back(static_cast<uint8_t>(v >> shift));
        }
    }
    std::vector<uint8_t> Png(const Picture &p, int n) {
        std::vector<uint8_t> raw;
        raw.reserve(static_cast<size_t>(n * 4 + 1) * n);
        for (int y = 0; y < n; y++) {
            raw.push_back(0);
            for (int x = 0; x < n; x++) {
                const uint32_t c = p[static_cast<size_t>(y) * n + x];
                raw.insert(raw.end(), {static_cast<uint8_t>(c), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 24)});
            }
        }
        uLongf size = compressBound(static_cast<uLong>(raw.size()));
        std::vector<uint8_t> packed(size);
        compress2(packed.data(), &size, raw.data(), static_cast<uLong>(raw.size()), 9);
        packed.resize(size);
        std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        const auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
            Put32(out, static_cast<uint32_t>(data.size()));
            const size_t from = out.size();
            out.insert(out.end(), type, type + 4);
            out.insert(out.end(), data.begin(), data.end());
            Put32(out, static_cast<uint32_t>(crc32(0, out.data() + from, static_cast<uInt>(out.size() - from))));
        };
        std::vector<uint8_t> head;
        Put32(head, static_cast<uint32_t>(n));
        Put32(head, static_cast<uint32_t>(n));
        head.insert(head.end(), {8, 6, 0, 0, 0});
        chunk("IHDR", head);
        chunk("IDAT", packed);
        chunk("IEND", {});
        return out;
    }
    bool Save(const std::string &file, const std::vector<uint8_t> &data) {
        const std::filesystem::path path(std::u8string(file.begin(), file.end()));
#ifdef _WIN32
        FILE *f = _wfopen(path.wstring().c_str(), L"wb");
#else
        FILE *f = fopen(path.c_str(), "wb");
#endif
        if (!f) {
            return false;
        }
        const bool all = fwrite(data.data(), 1, data.size(), f) == data.size();
        return fclose(f) == 0 && all;
    }
} // namespace

void MakeRomIcon(const std::vector<uint8_t> &program, const std::vector<uint8_t> &graphics) {
    Made().pixels.clear();
    Reader reader{program, graphics};
    uint32_t colours[std::size(kPalettes)][16] = {};
    for (size_t i = 0; i < std::size(kPalettes); i++) {
        reader.Palette(kPalettes[i], colours[i]);
    }
    std::vector<Picture> screens;
    for (const Portrait &p : kPortraits) {
        screens.emplace_back(static_cast<size_t>(kScreenWidth * kScreenHeight));
        for (size_t i = p.first; i < p.first + p.count; i++) {
            reader.Draw(kTiles[i], colours[kTiles[i].palette], screens.back());
        }
    }
    if (!reader.good || reader.sum != kSum) {
        fprintf(stderr, "no icon for this ROM set (%08X)\n", reader.sum);
        return;
    }
    if (kWeb) {
        LengthenWeb(screens[0]);
    }
    Picture out(static_cast<size_t>(kSize) * kSize);
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            const int side = Side(x / kCell, y / kCell);
            const Portrait &p = kPortraits[side == 1 ? std::size(kPortraits) - 1 : 0];
            out[static_cast<size_t>(y) * kSize + x] = side == 0 ? kSeam : side == 2 ? kInk : Backdrop(p.ramp, p.more, x / kCell, y / kCell);
        }
    }
    for (size_t i = 0; i < std::size(kPortraits); i++) {
        Place(kPortraits[i], screens[i], out);
    }
    // (the frame, and nothing outside it)
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            const int cx = x / kCell, cy = y / kCell;
            uint32_t &c = out[static_cast<size_t>(y) * kSize + x];
            if (!Inside(cx, cy, 0, 24)) {
                c = 0;
            } else if (!Inside(cx, cy, 3, 21)) {
                c = kInk;
            } else if (!Inside(cx, cy, 5, 19)) {
                c = Opaque(kFrame[std::clamp(static_cast<int>(4.5 - (cy + .5) / 30 + (Bayer(cx, cy) - .5) * .6), 0, 4)]);
            }
        }
    }
    Made().pixels = std::move(out);
}

const RomIcon &TheRomIcon() {
    return Made();
}

std::vector<uint32_t> RomIconAt(int size, bool mac) {
    if (!Made()) {
        return {};
    }
    const Picture from = mac ? WithMargin(Made().pixels) : Made().pixels;
    return size == kSize ? from : Shrink(from, kSize, size);
}

bool WriteRomIconPng(const std::string &file, int size) {
    return Made() && Save(file, Png(RomIconAt(size, false), size));
}

bool WriteRomIcon(const std::string &name) {
    if (!Made()) {
        return false;
    }
    // Windows': the pictures as PNGs, each with its line in the directory
    static constexpr int kIco[] = {16, 24, 32, 48, 64, 128, 256};
    std::vector<uint8_t> ico = {0, 0, 1, 0, static_cast<uint8_t>(std::size(kIco)), 0}, pictures;
    const auto little = [&](uint32_t v) {
        for (int shift = 0; shift < 32; shift += 8) {
            ico.push_back(static_cast<uint8_t>(v >> shift));
        }
    };
    for (const int n : kIco) {
        const std::vector<uint8_t> png = Png(RomIconAt(n, false), n);
        ico.insert(ico.end(), {static_cast<uint8_t>(n), static_cast<uint8_t>(n), 0, 0, 1, 0, 32, 0});
        little(static_cast<uint32_t>(png.size()));
        little(static_cast<uint32_t>(6 + 16 * std::size(kIco) + pictures.size()));
        pictures.insert(pictures.end(), png.begin(), png.end());
    }
    ico.insert(ico.end(), pictures.begin(), pictures.end());
    // macOS's
    static constexpr struct {
        const char *type;
        int size;
    } kIcns[] = {{"icp4", 16}, {"icp5", 32}, {"ic11", 32}, {"ic12", 64}, {"ic07", 128}, {"ic13", 256}, {"ic08", 256}, {"ic14", 512}, {"ic09", 512}, {"ic10", 1024}};
    const Picture mac = WithMargin(Made().pixels);
    std::vector<uint8_t> body, icns = {'i', 'c', 'n', 's'};
    for (const auto &[type, n] : kIcns) {
        const std::vector<uint8_t> png = Png(n == kSize ? mac : Shrink(mac, kSize, n), n);
        body.insert(body.end(), type, type + 4);
        Put32(body, static_cast<uint32_t>(png.size() + 8));
        body.insert(body.end(), png.begin(), png.end());
    }
    Put32(icns, static_cast<uint32_t>(body.size() + 8));
    icns.insert(icns.end(), body.begin(), body.end());
    return Save(name + ".ico", ico) && Save(name + ".icns", icns) && WriteRomIconPng(name + ".png", 256);
}

} // namespace port
