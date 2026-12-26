// SPDX-License-Identifier: GPL-3.0-only
// Part of cps2recomp (a change to it: real see-through in place of the board's).
//
// The CPS-2 cannot blend two colours. Its games stand in for it: a fighter's shadow is a solid oval, and a thing meant
// to be seen through is drawn as a mesh, every other pixel left out, or more of them the fainter it is. Here both are drawn half
// there, for a game's sources that ask (Video::seeThrough, Video::SetSmoothMeshes):
//  - MeshTiles finds, once, which tiles of the graphics ROMs have such a mesh and where in them, and gives each hole the
//    colour of the pixel beside it.
//  - SeeThroughLine keeps, for a line, what is drawn half there while the rest is drawn as the board draws it, and mixes
//    the two at the end.
// Used the same by video.cpp and native_render.cpp. Nothing here is the game's state.
#pragma once

#include <algorithm>
#include <bit>
#include <bitset>
#include <cstdint>
#include <cstring>
#include <vector>

namespace cps2recomp::native_video {

class MeshTiles {
public:
    // How much of what is drawn half there is seen, in sixteenths
    static constexpr int kWhole = 16, kHalf = 8;
    // A tile with a mesh: each pixel's pen, the mesh's holes filled, and how much of it is seen where it is the mesh's
    // (0: it is not, and is drawn as the board draws it)
    struct Tile {
        uint8_t pens[32][32];
        uint8_t seen[32][32];
        bool lines; // (a mesh of lines: only an object's. On a scroll screen it is a grating or a floor's boards)
    };
    enum Kind { k8 = 0, k16 = 1, k32 = 2 }; // (a scroll screen's number: its tiles' size; the objects' tiles are k16)

    MeshTiles(const uint8_t *graphics, size_t size) {
        m_index[k8].resize(size / 64 * 2);
        m_index[k16].resize(size / 128);
        m_index[k32].resize(size / 512);
        std::vector<Used> used; // (each tile's meshes)
        for (int kind = 0; kind < 3; kind++) {
            for (size_t n = 0; n < m_index[kind].size(); n++) {
                Tile tile;
                Used ways;
                const size_t at = kind == k8 ? n / 2 * 64 + (n & 1) * 4 : kind == k16 ? n * 128 : n * 512;
                m_index[kind][n] = 0;
                // (scroll screens' tiles are in the second 8 MB, objects' anywhere)
                if (kind != k16 && (at < 0x800000 || at >= 0x1000000)) {
                    continue;
                }
                if (Find(graphics + at, 8 << kind, kind == k32 ? 16 : 8, tile, ways) && (kind == k16 || !tile.lines)) {
                    m_tiles.push_back(tile);
                    used.push_back(ways);
                    m_index[kind][n] = static_cast<uint32_t>(m_tiles.size());
                }
            }
        }
        Pinholes(graphics, used);
        Beside(graphics, used);
        Edges(graphics);
    }
    // The tile whose first row is at `at` in the graphics (a k8's in the right half of its strip 4 on), or none
    const Tile *At(int kind, uint32_t at, bool object = false) const {
        const size_t n = kind == k8 ? at / 64 * 2 + ((at >> 2) & 1) : kind == k16 ? at / 128 : at / 512;
        const uint32_t index = n < m_index[kind].size() ? m_index[kind][n] : 0;
        const Tile *tile = index ? &m_tiles[index - 1] : nullptr;
        return tile && tile->lines && !object ? nullptr : tile;
    }
    size_t Count() const {
        return m_tiles.size();
    }

    // The meshes, four pixels by four again and again (a row four bits, the left pixel first): what Capcom's artists
    // fade a thing away with, a step after another (the cracks in X-Men vs. Street Fighter's floors go through the first
    // seven; Marvel Super Heroes' dust has the next two too), and lines, every other one left out
    struct Mesh {
        uint8_t rows[4];
        uint8_t seen; // (the pixels drawn of its sixteen)
    };
    static constexpr int kMeshes = 10, kLines = 9;
    static constexpr Mesh kMesh[kMeshes] = {
        {{0b0101, 0b1010, 0b0101, 0b1010}, 8}, {{0b0111, 0b1101, 0b0111, 0b1111}, 13}, {{0b0111, 0b1101, 0b0111, 0b1101}, 12},
        {{0b0011, 0b1100, 0b0011, 0b1100}, 8}, {{0b0001, 0b0100, 0b0001, 0b0100}, 4},  {{0b0000, 0b0001, 0b0000, 0b0100}, 2},
        {{0b0000, 0b0000, 0b0000, 0b0001}, 1}, {{0b0111, 0b1111, 0b1101, 0b1111}, 14}, {{0b0001, 0b1010, 0b0100, 0b1010}, 6},
        {{0b0000, 0b1111, 0b0000, 0b1111}, 8}};

    // A tile looked at: true, and it with its holes filled, if it has a mesh. To be one, a mesh has to go on for eight
    // pixels by four (the chessboard for four by four, a thin one or lines for eight by eight), or all of a tile's pixels
    // be a thin one's dots or lines, every other row. In a tile with one, four by four will do, and then the dots of its ragged edges
    using Used = std::bitset<160>; // (which of Ways)
    static bool Find(const uint8_t *data, int size, int rowBytes, Tile &tile, Used &used) {
        uint32_t opaque[32];
        uint32_t any = 0, every = 0xFFFFFFFFu;
        const uint32_t all = size == 32 ? 0xFFFFFFFFu : (1u << size) - 1;
        int drawn = 0;
        for (int y = 0; y < size; y++) {
            const uint8_t *row = data + y * rowBytes;
            opaque[y] = 0;
            for (int part = 0; part < size / 8; part++, row += 4) {
                uint8_t solid = static_cast<uint8_t>(~(row[0] & row[1] & row[2] & row[3]));
                solid = static_cast<uint8_t>((solid >> 4) | (solid << 4));
                solid = static_cast<uint8_t>(((solid & 0xCC) >> 2) | ((solid & 0x33) << 2));
                solid = static_cast<uint8_t>(((solid & 0xAA) >> 1) | ((solid & 0x55) << 1)); // (the left pixel in bit 0)
                opaque[y] |= static_cast<uint32_t>(solid) << (part * 8);
            }
            any |= opaque[y];
            every &= opaque[y];
            drawn += std::popcount(opaque[y]);
        }
        if (!any || (every & all) == all) {
            return false;
        }
        bool found = false;
        for (size_t n = 0; n < Ways().size(); n++) {
            const Way &way = Ways()[n];
            if (Match(opaque, size, all, drawn, way.mesh, way.rows, tile, found)) {
                used.set(n);
            }
        }
        if (!found) {
            return false;
        }
        Pens(data, size, rowBytes, tile);
        // (the holes: the colour of the nearest pixel drawn)
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                if (!tile.seen[y][x] || ((opaque[y] >> x) & 1)) {
                    continue;
                }
                int best = 1000;
                for (int sy = y < 4 ? 0 : y - 4; sy < size && sy <= y + 4; sy++) {
                    for (int sx = x < 4 ? 0 : x - 4; sx < size && sx <= x + 4; sx++) {
                        const int apart = (sx - x) * (sx - x) + (sy - y) * (sy - y);
                        if (((opaque[sy] >> sx) & 1) && apart < best) {
                            best = apart;
                            tile.pens[y][x] = tile.pens[sy][sx];
                        }
                    }
                }
                if (best == 1000) {
                    tile.seen[y][x] = 0;
                }
            }
        }
        return true;
    }

private:
    static void Pens(const uint8_t *data, int size, int rowBytes, Tile &tile) {
        for (int y = 0; y < size; y++) {
            const uint8_t *row = data + y * rowBytes;
            for (int x = 0; x < size; x++) {
                const uint8_t *part = row + (x >> 3) * 4;
                const int s = 7 - (x & 7);
                tile.pens[y][x] = static_cast<uint8_t>(((part[0] >> s) & 1) | (((part[1] >> s) & 1) << 1) | (((part[2] >> s) & 1) << 2) |
                                                       (((part[3] >> s) & 1) << 3));
            }
        }
    }

    // The first step of a fade that is not one of the meshes (the dust of Marvel Super Heroes and Marvel vs. Capcom): solid
    // but for a hole of one pixel every four along a row, a row in three, each such row two on from the one before. The
    // holes are closed; in the tiles beside, where only a few are, one by one
    void Pinholes(const uint8_t *graphics, std::vector<Used> &used) {
        const int count = static_cast<int>(m_index[k16].size());
        std::vector<bool> has(static_cast<size_t>(count));
        for (int pass = 0; pass < 2; pass++) {
            std::vector<int> found;
            for (int n = 0; n < count; n++) {
                if (m_index[k16][static_cast<size_t>(n)]) {
                    continue;
                }
                if (pass && !(n % kAcross && has[static_cast<size_t>(n - 1)]) && !(n % kAcross < kAcross - 1 && has[static_cast<size_t>(n + 1)]) &&
                    !(n >= kAcross && has[static_cast<size_t>(n - kAcross)]) && !(n + kAcross < count && has[static_cast<size_t>(n + kAcross)])) {
                    continue;
                }
                Tile tile;
                Pens(graphics + static_cast<size_t>(n) * 128, 16, 8, tile);
                memset(tile.seen, 0, sizeof(tile.seen));
                tile.lines = false;
                const auto drawn = [&](int x, int y) { return x < 0 || y < 0 || x > 15 || y > 15 || tile.pens[y][x] != kClear; };
                int holes = 0, places[12] = {};
                uint32_t rows[12] = {};
                for (int y = 0; y < 16; y++) {
                    for (int x = 0; x < 16; x++) {
                        int round = 0;
                        for (int k = 0; k < 9; k++) {
                            round += k != 4 && drawn(x + k % 3 - 1, y + k / 3 - 1) ? 1 : 0;
                        }
                        if (!drawn(x, y) && round == 8) {
                            const int place = y % 3 * 4 + ((x + y / 3 * 2) & 3);
                            tile.seen[y][x] = kWhole;
                            places[place]++;
                            rows[place] |= 1u << y;
                            holes++;
                        }
                    }
                }
                const auto most = std::max_element(places, places + 12);
                const int same = *most;
                if (!holes || same * 4 < holes * 3 || (!pass && (same < 6 || std::popcount(rows[most - places]) < 3))) {
                    continue;
                }
                for (int y = 0; y < 16; y++) {
                    for (int x = 0; x < 16; x++) {
                        if (tile.seen[y][x]) {
                            tile.pens[y][x] = tile.pens[y][x ? x - 1 : x + 1];
                        }
                    }
                }
                m_tiles.push_back(tile);
                used.push_back({});
                m_index[k16][static_cast<size_t>(n)] = static_cast<uint32_t>(m_tiles.size());
                found.push_back(n);
            }
            for (const int n : found) {
                has[static_cast<size_t>(n)] = true;
            }
        }
    }

    // The objects' tiles again: one beside a tile with a mesh, or one with a mesh in a part of it, whose every pixel drawn is
    // where that same mesh has one is all the mesh's, out to its ragged edges
    void Beside(const uint8_t *graphics, std::vector<Used> &used) {
        const int count = static_cast<int>(m_index[k16].size());
        std::vector<int> look;
        for (int n = 0; n < count; n++) {
            if (m_index[k16][static_cast<size_t>(n)]) {
                look.push_back(n);
            }
        }
        for (size_t next = 0; next < look.size(); next++) {
            const int from = look[next];
            const Used ways = used[m_index[k16][static_cast<size_t>(from)] - 1];
            static constexpr int kTo[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (const auto &to : kTo) {
                const int column = from % kAcross + to[0], n = from + to[0] + to[1] * kAcross;
                if (column < 0 || column >= kAcross || n < 0 || n >= count) {
                    continue;
                }
                const uint32_t index = m_index[k16][static_cast<size_t>(n)];
                if (index && (m_tiles[index - 1].lines || (n != from && (used[index - 1] & ways) == ways))) {
                    continue;
                }
                Tile tile;
                Pens(graphics + static_cast<size_t>(n) * 128, 16, 8, tile);
                for (size_t w = 0; w < Ways().size(); w++) {
                    const Way &way = Ways()[w];
                    if (!ways[w] || way.mesh == kLines) {
                        continue;
                    }
                    const uint8_t much = kMesh[way.mesh].seen;
                    const auto drawn = [&](int x, int y) { return x >= 0 && y >= 0 && x < 16 && y < 16 && tile.pens[y][x] != kClear; };
                    const auto round = [&](int x, int y) { return drawn(x - 1, y) + drawn(x + 1, y) + drawn(x, y - 1) + drawn(x, y + 1); };
                    int dots = 0, holes = 0;
                    bool all = true;
                    for (int y = 0; y < 16 && all; y++) {
                        for (int x = 0; x < 16; x++) {
                            const bool dot = (way.rows[y & 3] >> x) & 1;
                            if (drawn(x, y)) {
                                all = all && dot;
                                dots++;
                            } else {
                                holes += !dot && round(x, y) == 4 ? 1 : 0;
                            }
                        }
                    }
                    // (a mesh with more drawn than not: its holes have to be seen there)
                    if (!all || !dots || (much > 8 && holes < 2)) {
                        continue;
                    }
                    uint32_t at = m_index[k16][static_cast<size_t>(n)];
                    if (!at) {
                        Tile made = tile;
                        memset(made.seen, 0, sizeof(made.seen));
                        made.lines = false;
                        m_tiles.push_back(made);
                        used.push_back({});
                        at = m_index[k16][static_cast<size_t>(n)] = static_cast<uint32_t>(m_tiles.size());
                    }
                    if (n != from && !used[at - 1][w]) {
                        used[at - 1].set(w);
                        look.push_back(n);
                    }
                    Tile &put = m_tiles[at - 1];
                    for (int y = 0; y < 16; y++) {
                        for (int x = 0; x < 16; x++) {
                            if (put.seen[y][x]) {
                                continue;
                            }
                            if (drawn(x, y)) {
                                put.seen[y][x] = much;
                            } else if (!((way.rows[y & 3] >> x) & 1) && much > 8 && round(x, y) >= 3) {
                                put.seen[y][x] = much;
                                put.pens[y][x] = drawn(x - 1, y) ? tile.pens[y][x - 1] : tile.pens[y][x + 1];
                            }
                        }
                    }
                    break;
                }
            }
        }
    }

    // The objects' tiles again, for what is left of a chessboard at its ragged edges and in the tiles beside: a dot alone
    // (at most one of the four pixels round it drawn) that touches, corner to corner, one already the mesh's is the
    // mesh's too, and so is a hole among such dots. Across tiles as they lie in the ROMs, sixteen a row, which is how the
    // board puts a larger object together
    void Edges(const uint8_t *graphics) {
        constexpr int kSide = 18;
        const int count = static_cast<int>(m_index[k16].size());
        std::vector<int> look;
        std::vector<bool> asked(m_index[k16].size());
        const auto ask = [&](int n) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    const int at = n + dy * kAcross + dx;
                    if (at >= 0 && at < count && (n % kAcross) + dx >= 0 && (n % kAcross) + dx < kAcross && !asked[static_cast<size_t>(at)]) {
                        asked[static_cast<size_t>(at)] = true;
                        look.push_back(at);
                    }
                }
            }
        };
        const auto chess = [](uint8_t seen) { return seen == 8 || seen == 6; };
        for (int n = 0; n < count; n++) {
            if (const uint32_t index = m_index[k16][static_cast<size_t>(n)]; index && !m_tiles[index - 1].lines) {
                ask(n);
            }
        }
        constexpr int kMostLooks = 2000000; // (never near it: each look that asks for more has found a pixel)
        for (size_t next = 0; next < look.size() && next < kMostLooks; next++) {
            const int n = look[next];
            asked[static_cast<size_t>(n)] = false;
            // The tile with a pixel of those round it on each side: which are drawn, and which are a mesh's
            uint8_t pens[kSide][kSide], seen[kSide][kSide] = {};
            memset(pens, kClear, sizeof(pens));
            for (int y = 0; y < kSide; y++) {
                for (int x = 0; x < kSide; x++) {
                    const int px = x + 15, py = y + 15; // (from the corner of the tile up and to the left)
                    const int at = n + (py / 16 - 1) * kAcross + px / 16 - 1, column = n % kAcross + px / 16 - 1;
                    if (at < 0 || at >= count || column < 0 || column >= kAcross) {
                        continue;
                    }
                    const uint8_t *part = graphics + static_cast<size_t>(at) * 128 + (py & 15) * 8 + ((px & 15) >> 3) * 4;
                    const int s = 7 - (px & 7);
                    pens[y][x] = static_cast<uint8_t>(((part[0] >> s) & 1) | (((part[1] >> s) & 1) << 1) | (((part[2] >> s) & 1) << 2) |
                                                      (((part[3] >> s) & 1) << 3));
                    if (const uint32_t index = m_index[k16][static_cast<size_t>(at)]; index && !m_tiles[index - 1].lines) {
                        seen[y][x] = m_tiles[index - 1].seen[py & 15][px & 15];
                    }
                }
            }
            bool own = m_index[k16][static_cast<size_t>(n)] != 0;
            if (own && m_tiles[m_index[k16][static_cast<size_t>(n)] - 1].lines) {
                continue;
            }
            const auto add = [&](int x, int y, uint8_t much, uint8_t pen) {
                if (!own) {
                    Tile tile;
                    memset(&tile, 0, sizeof(tile));
                    Pens(graphics + static_cast<size_t>(n) * 128, 16, 8, tile);
                    m_tiles.push_back(tile);
                    m_index[k16][static_cast<size_t>(n)] = static_cast<uint32_t>(m_tiles.size());
                    own = true;
                }
                Tile &tile = m_tiles[m_index[k16][static_cast<size_t>(n)] - 1];
                tile.seen[y - 1][x - 1] = seen[y][x] = much;
                tile.pens[y - 1][x - 1] = pen;
            };
            bool any = false, more = true;
            while (more) {
                more = false;
                for (int y = 1; y <= 16; y++) {
                    for (int x = 1; x <= 16; x++) {
                        if (seen[y][x]) {
                            continue;
                        }
                        const int beside[4][2] = {{y - 1, x}, {y + 1, x}, {y, x - 1}, {y, x + 1}};
                        if (pens[y][x] != kClear) {
                            int drawn = 0;
                            for (const auto &at : beside) {
                                drawn += pens[at[0]][at[1]] != kClear ? 1 : 0;
                            }
                            const bool a = pens[y - 1][x - 1] != kClear, b = pens[y - 1][x + 1] != kClear,
                                       c = pens[y + 1][x - 1] != kClear, d = pens[y + 1][x + 1] != kClear;
                            if (drawn > 1 || (a && d && !b && !c) || (b && c && !a && !d)) {
                                continue; // (part of something solid, or of a slanting line)
                            }
                            for (int corner = 0; corner < 4; corner++) {
                                const int cy = corner & 2 ? y + 1 : y - 1, cx = corner & 1 ? x + 1 : x - 1;
                                if (pens[cy][cx] != kClear && chess(seen[cy][cx])) {
                                    add(x, y, seen[cy][cx], pens[y][x]);
                                    more = true;
                                    break;
                                }
                            }
                        } else {
                            int dots = 0;
                            uint8_t much = 0, pen = 0;
                            for (const auto &at : beside) {
                                if (pens[at[0]][at[1]] != kClear && chess(seen[at[0]][at[1]])) {
                                    dots++;
                                    much = seen[at[0]][at[1]];
                                    pen = pens[at[0]][at[1]];
                                }
                            }
                            if (dots >= 3) {
                                add(x, y, much, pen);
                                more = true;
                            }
                        }
                    }
                }
                any = any || more;
            }
            if (any) {
                ask(n);
            }
        }
    }

    static constexpr uint8_t kClear = 15;
    static constexpr int kAcross = 16; // (tiles a row, in the ROMs)

    // Each way each mesh can lie in a tile (a row 32 pixels)
    struct Way {
        int mesh;
        uint32_t rows[4];
    };
    static const std::vector<Way> &Ways() {
        static const std::vector<Way> ways = [] {
            std::vector<Way> list;
            for (int m = 0; m < kMeshes; m++) {
                for (int phase = 0; phase < 16; phase++) {
                    Way way = {m, {}};
                    for (int y = 0; y < 4; y++) {
                        const unsigned r = kMesh[m].rows[(y + phase / 4) & 3];
                        way.rows[y] = (((r << (phase & 3)) | (r >> (4 - (phase & 3)))) & 0xF) * 0x11111111u;
                    }
                    bool before = false;
                    for (const Way &w : list) {
                        before = before || (w.mesh == m && memcmp(w.rows, way.rows, sizeof(way.rows)) == 0);
                    }
                    if (!before) {
                        list.push_back(way);
                    }
                }
            }
            return list;
        }();
        return ways;
    }
    static bool Match(const uint32_t *opaque, int size, uint32_t all, int drawn, int m, const uint32_t *rows, Tile &tile, bool &found) {
        uint32_t same[32], four[32];
        const bool thin = kMesh[m].seen <= 4, sparse = kMesh[m].seen >= 14; // (sparse: a hole here and there)
        bool lone = (thin && drawn >= 4) || (m == kLines && drawn >= 8); // (every pixel drawn is one of the mesh's dots, or lines)
        int lines = 0;
        for (int y = 0; y < size; y++) {
            same[y] = ~(opaque[y] ^ rows[y & 3]) & all;
            four[y] = same[y] & (same[y] >> 1) & (same[y] >> 2) & (same[y] >> 3); // (bit x: x to x + 3 are)
            lone = lone && !(opaque[y] & ~rows[y & 3]);
            lines += opaque[y] ? 1 : 0;
        }
        const auto square = [&](int y) { return y + 3 < size ? four[y] & four[y + 1] & four[y + 2] & four[y + 3] : 0u; };
        lone = lone && (m != kLines || lines >= 5);
        bool here = lone;
        for (int y = 0; y + 3 < size && !here; y++) {
            const uint32_t at = square(y);
            here = m == 0        ? at != 0
                   : m == kLines ? y + 7 < size && (at & (at >> 4) & square(y + 4)) != 0
                   : thin || sparse ? y + 7 < size && (at & (at >> 4) & square(y + 4) & (square(y + 4) >> 4)) != 0
                                 : (at & (at >> 4)) != 0 || (y + 7 < size && (at & square(y + 4)) != 0);
        }
        if (!here) {
            return false;
        }
        uint32_t mesh[32] = {};
        for (int y = 0; y + 3 < size; y++) {
            const uint32_t at = square(y), wide = at | (at << 1) | (at << 2) | (at << 3);
            for (int k = 0; k < 4; k++) {
                mesh[y + k] |= wide;
            }
        }
        if (m == kLines) {
            // (lines: each as far as it goes, and the gaps between two)
            for (int y = 0; y < size; y++) {
                const uint32_t above = y ? opaque[y - 1] : 0, below = y + 1 < size ? opaque[y + 1] : 0;
                mesh[y] |= rows[y & 3] ? opaque[y] & ~above & ~below : above & below & ~opaque[y];
            }
        } else {
            // (the dots at its edges: as the mesh has them, with what is round them)
            uint32_t inner[32];
            for (int y = 0; y < size; y++) {
                inner[y] = same[y] & ((same[y] << 1) | 1u) & ((same[y] >> 1) | (1u << (size - 1)));
            }
            for (int y = 0; y < size; y++) {
                mesh[y] |= opaque[y] & inner[y] & (y ? inner[y - 1] : all) & (y + 1 < size ? inner[y + 1] : all);
                if (lone) {
                    mesh[y] |= opaque[y];
                }
            }
        }
        if (!found) {
            memset(&tile, 0, sizeof(tile));
            tile.lines = m == kLines;
            found = true;
        } else if (m == kLines) {
            return false;
        }
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                if (((mesh[y] >> x) & 1) && !tile.seen[y][x]) {
                    tile.seen[y][x] = kMesh[m].seen;
                }
            }
        }
        return true;
    }

    std::vector<uint32_t> m_index[3]; // (1 + its place in m_tiles; 0: no mesh)
    std::vector<Tile> m_tiles;
};

// What of a line is half there. The objects are drawn front to back and the scroll screens back to front, before them.
class SeeThroughLine {
public:
    static constexpr int kMaxWidth = 768;
    static constexpr uint16_t kNone = 0xFFFF;

    void Start(int width) {
        m_width = width;
        for (int x = 0; x < width; x++) {
            m_front[x] = m_second[x] = m_screen[x] = kNone;
            m_screenMark[x] = 0;
        }
    }
    // A scroll screen's pixel half there, over what the screens behind it drew; or a solid one, which covers any
    void Screen(int x, uint16_t pen, uint8_t mark, uint8_t seen) {
        m_screenSeen[x] = seen;
        m_screen[x] = pen;
        m_screenMark[x] = mark;
    }
    void ScreenSolid(int x) {
        m_screen[x] = kNone;
        m_screenMark[x] = 0;
    }
    // An object's pixel, where no object in front of it is solid. `mask`: the combinations of the screens' marks it is
    // behind. A solid one: takes the place of the screens' pen, and of the screen half there if it is in front of it
    void ObjectSolid(int x, uint8_t priority, uint32_t mask) {
        if (!((mask >> ((priority | m_screenMark[x]) & 0x1F)) & 1)) {
            m_screen[x] = kNone;
        }
    }
    // ... one half there: over all that is behind it. One of the same colours over another (a shadow on a shadow, the
    // tiles of one mesh) is not darker
    void ObjectHalf(int x, uint16_t pen, uint8_t seen) {
        if (m_front[x] == kNone) {
            m_front[x] = pen;
            m_frontSeen[x] = seen;
        } else if (m_second[x] == kNone && (m_front[x] >> 4) != (pen >> 4)) {
            m_second[x] = pen;
            m_secondSeen[x] = seen;
        }
    }
    // The object half there in front at a pixel, or kNone
    uint16_t Front(int x) const {
        return m_front[x];
    }
    // The line's colours, in place of `out`'s
    void Mix(uint32_t *out, const uint32_t *palette) const {
        for (int x = 0; x < m_width; x++) {
            if (m_screen[x] != kNone) {
                out[x] = Over(out[x], palette[m_screen[x]], m_screenSeen[x]);
            }
            if (m_second[x] != kNone) {
                out[x] = Over(out[x], palette[m_second[x]], m_secondSeen[x]);
            }
            if (m_front[x] != kNone) {
                out[x] = Over(out[x], palette[m_front[x]], m_frontSeen[x]);
            }
        }
    }
    // A colour over another, `seen` sixteenths of it
    static uint32_t Over(uint32_t under, uint32_t over, uint32_t seen) {
        const uint32_t left = 16 - seen;
        return ((((under & 0xFF00FF) * left + (over & 0xFF00FF) * seen + 0x080008) >> 4) & 0xFF00FF) |
               ((((under & 0x00FF00) * left + (over & 0x00FF00) * seen + 0x000800) >> 4) & 0x00FF00);
    }

private:
    int m_width = 0;
    uint16_t m_front[kMaxWidth], m_second[kMaxWidth], m_screen[kMaxWidth];
    uint8_t m_screenMark[kMaxWidth], m_screenSeen[kMaxWidth], m_frontSeen[kMaxWidth], m_secondSeen[kMaxWidth];
};

} // namespace cps2recomp::native_video
