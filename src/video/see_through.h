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
#include <array>
#include <bit>
#include <bitset>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <utility>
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
        Spread(graphics);
        Rims(graphics, k16);
        Rims(graphics, k32);
        Edges(graphics);
        Trim(graphics);
        Close(graphics, k8);
        Close(graphics, k16);
        Close(graphics, k32);
        Strokes(graphics, k16);
        Strokes(graphics, k32);
        for (const auto &tiles : LeftAlone()) {
            for (uint32_t n = tiles.first; n <= tiles.second && n < m_index[k16].size(); n++) {
                m_index[k16][n] = 0;
            }
        }
        for (const Row &row : ByHand()) {
            if (row.tile >= m_index[k16].size() || row.y >= 16) {
                continue;
            }
            uint32_t &index = m_index[k16][row.tile];
            Tile tile;
            Pens(graphics + static_cast<size_t>(row.tile) * 128, 16, 8, tile);
            if (!index) {
                Tile plain = tile;
                std::fill(&plain.seen[0][0], &plain.seen[0][0] + sizeof(plain.seen), static_cast<uint8_t>(0));
                plain.lines = false;
                m_tiles.push_back(plain);
                index = static_cast<uint32_t>(m_tiles.size());
            }
            Tile &done = m_tiles[index - 1];
            for (int x = 0; x < 16; x++) {
                const bool half = (row.half >> (15 - x)) & 1, none = (row.none >> (15 - x)) & 1;
                done.pens[row.y][x] = half ? row.pen : none ? static_cast<uint8_t>(15) : tile.pens[row.y][x];
                done.seen[row.y][x] = half ? static_cast<uint8_t>(kHalf) : none ? static_cast<uint8_t>(1) : static_cast<uint8_t>(0);
            }
        }
    }
    // Rows of objects' tiles settled one by one, where what is found is not enough (a band of dots whose edge has loose
    // ones): the pixels half there, of the colour `pen`, and the ones not there, the left one in bit 15; the row's others
    // are as the board draws them. A game's sources put them here before the meshes are switched on
    struct Row {
        uint32_t tile;
        uint8_t y;
        uint16_t half, none;
        uint8_t pen;
    };
    static std::vector<Row> &ByHand() {
        static std::vector<Row> rows;
        return rows;
    }
    // Objects' tiles, from the first to the last, drawn as the board draws them whatever is found in them: a game's sources
    // put them here before the meshes are switched on
    static std::vector<std::pair<uint32_t, uint32_t>> &LeftAlone() {
        static std::vector<std::pair<uint32_t, uint32_t>> tiles;
        return tiles;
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
        // (the holes: the colour of the nearest pixel drawn, one of the mesh's own before one of what is beside it)
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                if (!tile.seen[y][x] || ((opaque[y] >> x) & 1)) {
                    continue;
                }
                int best = 1000;
                for (int sy = y < 4 ? 0 : y - 4; sy < size && sy <= y + 4; sy++) {
                    for (int sx = x < 4 ? 0 : x - 4; sx < size && sx <= x + 4; sx++) {
                        const int apart = ((sx - x) * (sx - x) + (sy - y) * (sy - y)) * 2 + (tile.seen[sy][sx] ? 0 : 1);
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

    // The dots of the thinnest meshes at a cloud's ragged edges, which Beside finds one by one: what is between them is the
    // cloud's too, as far as the next dot would be
    void Spread(const uint8_t *graphics) {
        const int count = static_cast<int>(m_index[k16].size()), all = static_cast<int>(m_tiles.size());
        std::vector<int> look;
        for (int n = 0; n < count; n++) {
            if (const int index = static_cast<int>(m_index[k16][static_cast<size_t>(n)]); index && index <= all && !m_tiles[static_cast<size_t>(index) - 1].lines) {
                look.push_back(n);
            }
        }
        for (const int n : look) {
            Tile plain;
            Pens(graphics + static_cast<size_t>(n) * 128, 16, 8, plain);
            for (int y = 0; y < 16; y++) {
                for (int x = 0; x < 16; x++) {
                    uint8_t much = m_tiles[m_index[k16][static_cast<size_t>(n)] - 1].seen[y][x];
                    const uint8_t pen = plain.pens[y][x];
                    if (!much || much > 4 || pen == kClear) {
                        continue;
                    }
                    // (four by four to a dot, or two dots: it may have been taken for a thicker one's)
                    int round = 0;
                    for (int k = 0; k < 25; k++) {
                        const int bx = x + k % 5 - 2 + 16, by = y + k / 5 - 2 + 16, column = n % kAcross + bx / 16 - 1, at = n + bx / 16 - 1 + (by / 16 - 1) * kAcross;
                        round += column >= 0 && column < kAcross && at >= 0 && at < count && PenAt(graphics + static_cast<size_t>(at) * 128, bx & 15, by & 15) != kClear ? 1 : 0;
                    }
                    if (round < 5 && much == 4) {
                        much = m_tiles[m_index[k16][static_cast<size_t>(n)] - 1].seen[y][x] = 2;
                    }
                    const int reach = much == 4 ? 1 : 2;
                    for (int dy = -reach; dy <= reach; dy++) {
                        for (int dx = -reach; dx <= reach; dx++) {
                            const int tx = x + dx + 16, ty = y + dy + 16, column = n % kAcross + tx / 16 - 1, at = n + tx / 16 - 1 + (ty / 16 - 1) * kAcross;
                            if (std::abs(dx) + std::abs(dy) > (reach == 1 ? 1 : 3) || column < 0 || column >= kAcross || at < 0 || at >= count) {
                                continue;
                            }
                            uint32_t &index = m_index[k16][static_cast<size_t>(at)];
                            if (!index) {
                                Tile made;
                                memset(&made, 0, sizeof(made));
                                Pens(graphics + static_cast<size_t>(at) * 128, 16, 8, made);
                                if (Empty(graphics + static_cast<size_t>(at) * 128)) {
                                    continue; // (which the game need not have put there)
                                }
                                m_tiles.push_back(made);
                                index = static_cast<uint32_t>(m_tiles.size());
                            }
                            Tile &tile = m_tiles[index - 1];
                            if (!tile.lines && !tile.seen[ty & 15][tx & 15] && tile.pens[ty & 15][tx & 15] == kClear) {
                                tile.seen[ty & 15][tx & 15] = much;
                                tile.pens[ty & 15][tx & 15] = pen;
                            }
                        }
                    }
                }
            }
        }
    }
    static uint8_t PenAt(const uint8_t *data, int x, int y) { // (of a tile of 16)
        const uint8_t *part = data + y * 8 + (x >> 3) * 4;
        const int s = 7 - (x & 7);
        return static_cast<uint8_t>(((part[0] >> s) & 1) | (((part[1] >> s) & 1) << 1) | (((part[2] >> s) & 1) << 2) | (((part[3] >> s) & 1) << 3));
    }
    static bool Empty(const uint8_t *data) {
        return std::all_of(data, data + 128, [](uint8_t b) { return b == 0xFF; });
    }

    // The narrow bands of a chessboard round a thing's outline (the flashes of a hit, the dust), too thin for Find: two rows
    // of it or more, going on for a while whichever way they turn; or one, a row of teeth on something solid. Looked for with
    // the tiles side by side as they lie in the ROMs, 256 pixels across
    void Rims(const uint8_t *graphics, int kind) {
        constexpr int kWide = 256, kLeast = 4; // (the least two by two squares of a band)
        const int size = 8 << kind, bytes = size * size / 2, across = kWide / size;
        const int first = kind == k32 ? 0x800000 / bytes : 0;
        const int count = std::min(static_cast<int>(m_index[kind].size()), kind == k32 ? 0x1000000 / bytes : 1 << 30) / across * across;
        const int height = (count - first) / across * size;
        if (height <= 0) {
            return;
        }
        using Line = std::array<uint64_t, 4>; // (the left pixel in the first one's bit 0)
        std::vector<Line> drawn(static_cast<size_t>(height) + 2, Line{}); // (a clear line above and below)
        for (int y = 0; y < height; y++) {
            for (int part = 0; part < kWide / 8; part++) {
                const size_t n = static_cast<size_t>(first + y / size * across + part * 8 / size);
                const uint8_t *data = graphics + n * static_cast<size_t>(bytes) + (y % size) * (size / 2) + (part % (size / 8)) * 4;
                uint8_t solid = static_cast<uint8_t>(~(data[0] & data[1] & data[2] & data[3]));
                solid = static_cast<uint8_t>((solid >> 4) | (solid << 4));
                solid = static_cast<uint8_t>(((solid & 0xCC) >> 2) | ((solid & 0x33) << 2));
                solid = static_cast<uint8_t>(((solid & 0xAA) >> 1) | ((solid & 0x55) << 1));
                drawn[static_cast<size_t>(y) + 1][static_cast<size_t>(part) / 8] |= static_cast<uint64_t>(solid) << (part % 8 * 8);
            }
        }
        const auto next = [](const Line &l) { // (each pixel's the one at its right)
            Line to;
            for (size_t k = 0; k < 4; k++) {
                to[k] = (l[k] >> 1) | (k < 3 ? l[k + 1] << 63 : 0);
            }
            return to;
        };
        const auto last = [](const Line &l) { // (... at its left)
            Line to;
            for (size_t k = 0; k < 4; k++) {
                to[k] = (l[k] << 1) | (k ? l[k - 1] >> 63 : 0);
            }
            return to;
        };
        const auto is = [&](const std::vector<Line> &of, int x, int y) {
            return x >= 0 && x < kWide && y >= 0 && y < static_cast<int>(of.size()) && ((of[static_cast<size_t>(y)][static_cast<size_t>(x) / 64] >> (x & 63)) & 1);
        };
        // (the squares of two by two with one slant drawn alone, and the other's: a square beside one of the other slant is a
        // chessboard's, where a slanting line's have only their own)
        std::vector<Line> down(drawn.size(), Line{}), up(drawn.size(), Line{}), band(drawn.size(), Line{}), half(drawn.size(), Line{});
        for (size_t y = 0; y + 1 < drawn.size(); y++) {
            const Line a = drawn[y], b = next(a), c = drawn[y + 1], d = next(c);
            for (size_t k = 0; k < 4; k++) {
                down[y][k] = a[k] & ~b[k] & ~c[k] & d[k];
                up[y][k] = ~a[k] & b[k] & c[k] & ~d[k];
            }
        }
        for (size_t y = 0; y + 1 < drawn.size(); y++) {
            const Line dr = next(down[y]), dl = last(down[y]), ur = next(up[y]), ul = last(up[y]);
            for (size_t k = 0; k < 4; k++) {
                const uint64_t beside = (y ? up[y - 1][k] : 0) | up[y + 1][k], other = (y ? down[y - 1][k] : 0) | down[y + 1][k];
                band[y][k] = (down[y][k] & (ur[k] | ul[k] | beside)) | (up[y][k] & (dr[k] | dl[k] | other));
            }
        }
        std::vector<std::pair<int, int>> part;
        for (int y = 0; y < static_cast<int>(band.size()); y++) {
            for (size_t k = 0; k < 4; k++) {
                while (band[static_cast<size_t>(y)][k]) {
                    part.assign(1, {static_cast<int>(k) * 64 + std::countr_zero(band[static_cast<size_t>(y)][k]), y});
                    band[static_cast<size_t>(y)][k] &= band[static_cast<size_t>(y)][k] - 1;
                    for (size_t at = 0; at < part.size(); at++) {
                        const auto [px, py] = part[at];
                        for (int n = 0; n < 9; n++) {
                            const int x = px + n % 3 - 1, to = py + n / 3 - 1;
                            if (is(band, x, to)) {
                                band[static_cast<size_t>(to)][static_cast<size_t>(x) / 64] &= ~(uint64_t{1} << (x & 63));
                                part.push_back({x, to});
                            }
                        }
                    }
                    for (size_t at = 0; part.size() >= kLeast && at < part.size(); at++) {
                        for (int n = 0; n < 4; n++) {
                            const int x = part[at].first + (n & 1), to = part[at].second + n / 2;
                            if (x < kWide) {
                                half[static_cast<size_t>(to)][static_cast<size_t>(x) / 64] |= uint64_t{1} << (x & 63);
                            }
                        }
                    }
                }
            }
        }
        // (teeth: four or more, a gap of a pixel between each, along the top or the bottom of something solid, or its sides)
        const auto mark = [&](int x, int y) {
            if (x >= 0 && x < kWide && y >= 0 && y < static_cast<int>(half.size())) {
                half[static_cast<size_t>(y)][static_cast<size_t>(x) / 64] |= uint64_t{1} << (x & 63);
            }
        };
        std::vector<Line> tooth[2] = {std::vector<Line>(drawn.size(), Line{}), std::vector<Line>(drawn.size(), Line{})}; // (on their sides)
        for (size_t y = 1; y + 1 < drawn.size(); y++) {
            const Line &o = drawn[y], &above = drawn[y - 1], &below = drawn[y + 1];
            const Line r = next(o), l = last(o);
            Line teeth[2];
            for (size_t k = 0; k < 4; k++) {
                teeth[0][k] = o[k] & ~r[k] & ~l[k] & ~above[k] & below[k];
                teeth[1][k] = o[k] & ~r[k] & ~l[k] & above[k] & ~below[k];
                tooth[0][y][k] = o[k] & ~above[k] & ~below[k] & ~l[k] & r[k];
                tooth[1][y][k] = o[k] & ~above[k] & ~below[k] & l[k] & ~r[k];
            }
            for (const Line &t : teeth) {
                const Line two = next(next(t)), four = next(next(two)), six = next(next(four));
                for (size_t k = 0; k < 4; k++) {
                    for (uint64_t from = t[k] & two[k] & four[k] & six[k]; from; from &= from - 1) {
                        for (int n = 0; n < 7; n++) {
                            mark(static_cast<int>(k) * 64 + std::countr_zero(from) + n, static_cast<int>(y));
                        }
                    }
                }
            }
        }
        for (const std::vector<Line> &t : tooth) {
            for (size_t y = 0; y + 6 < t.size(); y++) {
                for (size_t k = 0; k < 4; k++) {
                    for (uint64_t from = t[y][k] & t[y + 2][k] & t[y + 4][k] & t[y + 6][k]; from; from &= from - 1) {
                        for (int n = 0; n < 7; n++) {
                            mark(static_cast<int>(k) * 64 + std::countr_zero(from), static_cast<int>(y) + n);
                        }
                    }
                }
            }
        }
        // (put in the tiles, those that were not a mesh's already)
        for (int y = 0; y < height; y++) {
            const size_t line = static_cast<size_t>(y) + 1;
            for (size_t k = 0; k < 4; k++) {
                for (uint64_t left = half[line][k]; left; left &= left - 1) {
                    const int x = static_cast<int>(k) * 64 + std::countr_zero(left);
                    const size_t n = static_cast<size_t>(first + y / size * across + x / size);
                    if (!m_index[kind][n]) {
                        Tile made;
                        memset(&made, 0, sizeof(made));
                        Pens(graphics + n * static_cast<size_t>(bytes), size, size / 2, made);
                        m_tiles.push_back(made);
                        m_index[kind][n] = static_cast<uint32_t>(m_tiles.size());
                    }
                    Tile &tile = m_tiles[m_index[kind][n] - 1];
                    uint8_t &seen = tile.seen[y % size][x % size];
                    if (seen || tile.lines) {
                        continue;
                    }
                    if (!is(drawn, x, static_cast<int>(line))) {
                        // (a hole: the pen of a dot beside it, of the one with least drawn round it, which is the band's own)
                        static constexpr int kBeside[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                        int least = 5;
                        for (const auto &to : kBeside) {
                            const int bx = x + to[0], by = static_cast<int>(line) + to[1];
                            if (!is(drawn, bx, by) || by < 1 || by > height) {
                                continue;
                            }
                            int round = 0;
                            for (const auto &on : kBeside) {
                                round += is(drawn, bx + on[0], by + on[1]) ? 1 : 0;
                            }
                            if (round < least) {
                                least = round;
                                const size_t m = static_cast<size_t>(first + (by - 1) / size * across + bx / size);
                                const uint8_t *data = graphics + m * static_cast<size_t>(bytes) + ((by - 1) % size) * (size / 2) + (bx % size >> 3) * 4;
                                const int s = 7 - (bx & 7);
                                tile.pens[y % size][x % size] = static_cast<uint8_t>(((data[0] >> s) & 1) | (((data[1] >> s) & 1) << 1) |
                                                                                      (((data[2] >> s) & 1) << 2) | (((data[3] >> s) & 1) << 3));
                            }
                        }
                        if (least == 5) {
                            continue;
                        }
                    }
                    seen = kHalf;
                }
            }
        }
    }

    // The thinnest strokes (the trail of Marvel Super Heroes' FIGHT): dots one by one, a pixel between each and the next, a
    // line of them or two. Where six or more follow each other so, straight on or a pixel aside, what is between them is the
    // stroke's too, evenly. A slanting line's pixels are no such dots.
    void Strokes(const uint8_t *graphics, int kind) {
        constexpr int kWide = 256;
        constexpr size_t kLeast = 6;
        const int size = 8 << kind, bytes = size * size / 2, across = kWide / size;
        const int first = kind == k32 ? 0x800000 / bytes : 0;
        const int count = std::min(static_cast<int>(m_index[kind].size()), kind == k32 ? 0x1000000 / bytes : 1 << 30) / across * across;
        const int height = (count - first) / across * size;
        if (height <= 0) {
            return;
        }
        const auto tileOf = [&](int x, int y) { return static_cast<size_t>(first + y / size * across + x / size); };
        const auto penOf = [&](int x, int y) {
            const uint8_t *data = graphics + tileOf(x, y) * static_cast<size_t>(bytes) + (y % size) * (size / 2) + (x % size >> 3) * 4;
            const int s = 7 - (x & 7);
            return static_cast<uint8_t>(((data[0] >> s) & 1) | (((data[1] >> s) & 1) << 1) | (((data[2] >> s) & 1) << 2) | (((data[3] >> s) & 1) << 3));
        };
        // (which are drawn, a bit each)
        std::vector<uint8_t> drawn(static_cast<size_t>(height) * kWide / 8), dots(drawn.size());
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < kWide; x += 8) {
                const uint8_t *data = graphics + tileOf(x, y) * static_cast<size_t>(bytes) + (y % size) * (size / 2) + (x % size >> 3) * 4;
                drawn[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(x) / 8] = static_cast<uint8_t>(~(data[0] & data[1] & data[2] & data[3]));
            }
        }
        const auto put = [&](int x, int y, uint8_t much, uint8_t pen) {
            const size_t n = tileOf(x, y);
            if (!m_index[kind][n]) {
                Tile made;
                memset(&made, 0, sizeof(made));
                Pens(graphics + n * static_cast<size_t>(bytes), size, size / 2, made);
                m_tiles.push_back(made);
                m_index[kind][n] = static_cast<uint32_t>(m_tiles.size());
            }
            Tile &tile = m_tiles[m_index[kind][n] - 1];
            if (!tile.lines && !tile.seen[y % size][x % size]) {
                tile.seen[y % size][x % size] = much;
                tile.pens[y % size][x % size] = pen;
            }
        };
        const auto is = [&](const std::vector<uint8_t> &of, int x, int y) {
            return x >= 0 && x < kWide && y >= 0 && y < height && ((of[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(x) / 8] >> (7 - (x & 7))) & 1);
        };
        for (int y = 0; y < height; y++) {
            for (int part = 0; part < kWide / 8; part++) {
                const uint8_t solid = drawn[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(part)];
                // (alone from left to right and up and down)
                const unsigned left = (solid >> 1) | (is(drawn, part * 8 - 1, y) ? 0x80u : 0u), right = (solid << 1) | (is(drawn, part * 8 + 8, y) ? 1u : 0u);
                const unsigned above = y ? drawn[static_cast<size_t>(y - 1) * (kWide / 8) + static_cast<size_t>(part)] : 0;
                const unsigned below = y + 1 < height ? drawn[static_cast<size_t>(y + 1) * (kWide / 8) + static_cast<size_t>(part)] : 0;
                const size_t tile = tileOf(part * 8, y);
                for (unsigned alone = solid & ~left & ~right & ~above & ~below & 0xFFu; alone; alone &= alone - 1) {
                    const int bit = std::countr_zero(alone), x = part * 8 + 7 - bit;
                    const auto on = [&](int dx, int dy) { return is(drawn, x + dx, y + dy); };
                    if ((on(-1, -1) && on(1, 1)) || (on(1, -1) && on(-1, 1))) {
                        continue;
                    }
                    const uint32_t index = m_index[kind][tile];
                    if (!index || (!m_tiles[index - 1].lines && !m_tiles[index - 1].seen[y % size][x % size])) {
                        dots[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(part)] |= static_cast<uint8_t>(1u << bit);
                    }
                }
            }
        }
        std::vector<uint8_t> kept(dots.size());
        static constexpr int kNext[12][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {2, 1}, {2, -1}, {-2, 1}, {-2, -1}, {1, 2}, {1, -2}, {-1, 2}, {-1, -2}};
        std::vector<std::pair<int, int>> part;
        for (size_t at8 = 0; at8 < dots.size(); at8++) {
            while (dots[at8]) {
                const int bit = std::countr_zero(static_cast<unsigned>(dots[at8]));
                part.assign(1, {static_cast<int>(at8 % (kWide / 8)) * 8 + 7 - bit, static_cast<int>(at8 / (kWide / 8))});
                dots[at8] &= static_cast<uint8_t>(dots[at8] - 1);
                for (size_t at = 0; at < part.size(); at++) {
                    const auto here = part[at];
                    for (const auto &next : kNext) {
                        const int x = here.first + next[0], y = here.second + next[1];
                        if (is(dots, x, y)) {
                            dots[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(x) / 8] &= static_cast<uint8_t>(~(0x80u >> (x & 7)));
                            part.push_back({x, y});
                        }
                    }
                }
                if (part.size() < kLeast) {
                    continue;
                }
                for (const auto &[x, y] : part) {
                    kept[static_cast<size_t>(y) * (kWide / 8) + static_cast<size_t>(x) / 8] |= static_cast<uint8_t>(0x80u >> (x & 7));
                }
            }
        }
        // (a dot counts four where it is, two beside it and one across; a line of dots comes to four all along it)
        for (int y = 0; y < height; y++) {
            for (int part8 = 0; part8 < kWide / 8; part8++) {
                const auto near8 = [&](int row) {
                    return row >= 0 && row < height && (kept[static_cast<size_t>(row) * (kWide / 8) + static_cast<size_t>(part8)] ||
                        is(kept, part8 * 8 - 1, row) || is(kept, part8 * 8 + 8, row));
                };
                if (!near8(y - 1) && !near8(y) && !near8(y + 1)) {
                    continue;
                }
                for (int x = part8 * 8; x < part8 * 8 + 8; x++) {
                    const bool dot = is(kept, x, y);
                    if (!dot && is(drawn, x, y)) {
                        continue;
                    }
                    int sum = 0;
                    uint8_t pen = dot ? penOf(x, y) : uint8_t{0xF};
                    for (int dy = -1; dy <= 1; dy++) {
                        for (int dx = -1; dx <= 1; dx++) {
                            if (is(kept, x + dx, y + dy)) {
                                sum += (2 - std::abs(dx)) * (2 - std::abs(dy));
                                pen = pen == 0xF ? penOf(x + dx, y + dy) : pen;
                            }
                        }
                    }
                    if (sum >= 3) {
                        put(x, y, static_cast<uint8_t>(std::min<int>(kHalf, sum * 2)), pen);
                    }
                }
            }
        }
    }

    // A chessboard is found four pixels by four at a time, and so its holes go on past a slanting edge of it: those with
    // fewer than two of its dots beside them are nothing's
    void Trim(const uint8_t *graphics) {
        const int count = static_cast<int>(m_index[k16].size());
        for (int n = 0; n < count; n++) {
            const uint32_t index = m_index[k16][static_cast<size_t>(n)];
            if (!index || m_tiles[index - 1].lines) {
                continue;
            }
            Tile &tile = m_tiles[index - 1], plain;
            Pens(graphics + static_cast<size_t>(n) * 128, 16, 8, plain);
            for (int y = 0; y < 16; y++) {
                for (int x = 0; x < 16; x++) {
                    if (tile.seen[y][x] != kHalf || plain.pens[y][x] != kClear) {
                        continue;
                    }
                    int dots = 0, sides = 0;
                    static constexpr int kBeside[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                    for (const auto &to : kBeside) {
                        const int bx = x + to[0], by = y + to[1];
                        const bool in = bx >= 0 && by >= 0 && bx < 16 && by < 16;
                        sides += in ? 1 : 0;
                        dots += in && plain.pens[by][bx] != kClear ? 1 : 0;
                    }
                    // (at the tile's border what is beyond is another tile's, whichever the game puts there)
                    if (dots < (sides < 4 ? 1 : 2)) {
                        tile.seen[y][x] = 0;
                        tile.pens[y][x] = kClear;
                    }
                }
            }
        }
    }

    // The row or the column of a chessboard that touches something solid (the frame round a box of words, or a bar): its dots
    // are joined to that on one side, and its holes shut in on all four. They are the mesh's when the row beyond is
    void Close(const uint8_t *graphics, int kind) {
        const int size = 8 << kind;
        for (size_t n = 0; n < m_index[kind].size(); n++) {
            const uint32_t index = m_index[kind][n];
            if (!index || m_tiles[index - 1].lines) {
                continue;
            }
            Tile &tile = m_tiles[index - 1], plain;
            const Tile was = tile;
            Pens(graphics + (kind == k8 ? n / 2 * 64 + (n & 1) * 4 : n * static_cast<size_t>(size * size / 2)), size, kind == k8 ? 8 : size / 2, plain);
            const auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < size && y < size; };
            const auto drawn = [&](int x, int y) { return plain.pens[y][x] != kClear; };
            const auto meshed = [&](int x, int y) { return in(x, y) && was.seen[y][x] == kHalf; };
            for (int y = 0; y < size; y++) {
                for (int x = 0; x < size; x++) {
                    if (was.seen[y][x]) {
                        continue;
                    }
                    static constexpr int kTo[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}}; // (where the mesh is from here)
                    for (const auto &to : kTo) {
                        // (straight on, and both sides of that: all the mesh's, but for what is beyond the tile)
                        const int fx = x + to[0], fy = y + to[1], ax = to[1], ay = to[0];
                        if (!meshed(fx, fy) || (in(fx + ax, fy + ay) && !meshed(fx + ax, fy + ay)) || (in(fx - ax, fy - ay) && !meshed(fx - ax, fy - ay))) {
                            continue;
                        }
                        const bool dot = drawn(x, y);
                        const auto other = [&](int bx, int by) { return !in(bx, by) || drawn(bx, by) != dot; };
                        if (!other(fx, fy) || !other(x + ax, y + ay) || !other(x - ax, y - ay) || (!in(x + ax, y + ay) && !in(x - ax, y - ay))) {
                            continue; // (not the chessboard going on)
                        }
                        if (!dot) {
                            if (in(x - to[0], y - to[1]) && !drawn(x - to[0], y - to[1])) {
                                continue; // (open behind: the mesh's edge, not something solid)
                            }
                            // (the colour of the dot at its side, as the row's)
                            tile.pens[y][x] = in(x - ax, y - ay) ? plain.pens[y - ay][x - ax] : plain.pens[y + ay][x + ax];
                        }
                        tile.seen[y][x] = kHalf;
                        break;
                    }
                }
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
