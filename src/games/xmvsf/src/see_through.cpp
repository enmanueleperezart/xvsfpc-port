// SPDX-License-Identifier: GPL-3.0-only
//
// X-Men vs. Street Fighter: the fighters' shadows and what the game draws as a mesh, half there (video/see_through.h).
// Only the picture: the game runs the same. The shadows are objects of colour set 08 (xmvsf.h, kShadowSet), but so are the
// sparks of some moves and Gambit's face where the characters are chosen: they are told by their tiles, the ovals' ends at
// 1F1AA-1F1C3 and what is between them, 1D334 (from the object lists of the movies' fights).
// The car Sabretooth is picked up in when he wins stands on a shadow of its own: 2FBD3, 2FBDE-2FBE0 and 2FBE3, black
// from edge to edge. The tyres are as black, but are other objects (from the object lists of the car coming in, frame by
// frame), and stay whole.
#include "xmvsf.h"

#include <algorithm>

#include "machine.h"
#include "../../../video/see_through.h"

namespace cps2recomp {

// The screen with the winner's words is a comic's page: every panel on it has a dark line all round but the winners', whose
// bottom has none (from the background's map: that panel is columns 31-352 and ends at line 143, over the lower
// panels' tiles 123A, 123B... of the 32-pixel screen). It is drawn on the first line of the gutter below, in the
// colour of the panel's own sides, and goes behind what stands out of the lower panels there. The
// fighters' pictures are cut on the same line, and where one stands out of the panel (Storm's cape, Sabretooth) it has the
// line under it too, but not the empty gutter beside it.
static native_video::EdgeLine PanelEdge(const Machine &machine) {
    static constexpr int kLine = 144, kLeft = 31, kRight = 352, kPictures = 5; // (their level against the screens)
    static constexpr uint16_t kFirstTile = 0x123A, kSide = 0x230, kGutter = 0x60C; // (pens: colour set and pen)
    native_video::EdgeLine edge;
    const uint32_t map = (static_cast<uint32_t>(machine.cpsA[3]) * 256) & ~0x3FFFu & 0x3FFFF;
    const uint32_t x = machine.cpsA[10] + 64u, y = machine.cpsA[11] + kLine + 16u;
    bool shown = !(x & 0x7FF) && (y & 0x7FF) == 160 && map + 5 * 4 + 36 <= machine.videoRam.size();
    for (uint32_t column = 0; shown && column < 2; column++) {
        const uint8_t *cell = &machine.videoRam[map + (5 + column * 8) * 4]; // (its sixth row, a column every eight)
        shown = (cell[0] << 8 | cell[1]) == static_cast<int>(kFirstTile + column);
    }
    // (or by the tail of the balloon with the words, 1C5D0: the first picture's objects are taken before the background is
    // set to where it is drawn)
    const uint16_t *const taken = machine.video.LatchedObjects();
    for (int n = 0; !shown && n < 0x1000 && (taken[n + 3] & 0xFF00) != 0xFF00; n += 4) {
        shown = taken[n + 2] == 0xC5D0 && taken[n] >> 13 == 7 && native_video::FirstTile(taken[n + 2], taken[n + 1], false) == 0x1C5D0;
    }
    if (!shown) {
        return edge;
    }
    edge.line = kLine;
    edge.left = kLeft;
    edge.right = kRight;
    edge.pen = kSide;
    edge.over = kGutter;
    // The pictures' last line, from the objects as they were last taken
    const uint8_t *graphics = machine.video.Graphics();
    const uint16_t *list = machine.video.LatchedObjects();
    for (int n = 0; n < 0x400 && (list[n * 4 + 3] & 0xFF00) != 0xFF00; n++) {
        const uint16_t *o = &list[n * 4], attributes = o[3];
        if (o[0] >> 13 != kPictures) {
            continue;
        }
        const bool relative = attributes & 0x80, flipX = attributes & 0x20, flipY = attributes & 0x40;
        const int across = ((attributes >> 8) & 15) + 1, down = ((attributes >> 12) & 15) + 1;
        const int left = o[0] - (relative ? 0 : machine.objectRegs[4]), top = o[1] - (relative ? 0 : machine.objectRegs[5]);
        const int row = (kLine - 1 - top) & 0x3FF;
        if (row >= down * 16) {
            continue;
        }
        const uint32_t first = native_video::FirstTile(o[2], o[1], false);
        for (int k = 0; k < across * 16; k++) {
            const int at = (left + k) & 0x3FF;
            if (at >= 384 || (at >= kLeft && at <= kRight)) {
                continue;
            }
            const int cx = flipX ? across - 1 - k / 16 : k / 16, cy = flipY ? down - 1 - row / 16 : row / 16;
            const uint32_t tile = across == 1 && down == 1 ? first : native_video::BlockTile(first, cx, cy, flipX || flipY, false);
            const int px = flipX ? 15 - k % 16 : k % 16, py = flipY ? 15 - row % 16 : row % 16;
            const size_t from = static_cast<size_t>(tile) * 128 + static_cast<size_t>(py * 8 + (px >> 3) * 4);
            if (from + 4 > machine.video.GraphicsSize()) {
                continue;
            }
            const int planes = graphics[from] & graphics[from + 1] & graphics[from + 2] & graphics[from + 3];
            if (!(planes & (0x80 >> (px & 7)))) { // (all four set: pen 15, nothing)
                edge.also[at / 32] |= 1u << (at % 32);
            }
        }
    }
    return edge;
}

static Machine *g_shown = nullptr; // (whose picture it is, from before its frame)

// ... and on that screen, the outer one of Wolverine's three claws, a picture of its own (1BDFD) that stands by itself out
// of the panel, comes eighteen pixels nearer the others, to be inside it, and the middle one six away from it, to be halfway
// between the two: it is the first column of his arm's block (1BDC0, four tiles by five), which becomes two, the claw in
// front (console.cpp has this called with the objects taken)
void ClawIntoPanel(uint16_t *list, int &last) {
    static constexpr int kLeft = 64 + 31, kOuterBy = 18, kMiddleBy = 6; // (an object's 64 is the picture's first column)
    static constexpr uint16_t kOuter = 0xBDFD, kArm = 0xBDC0;
    const auto is = [&](int n, uint16_t tile) { return list[n + 2] == tile && native_video::FirstTile(tile, list[n + 1], false) == 0x10000u + tile; };
    const auto move = [&](int n, int by) { list[n] = static_cast<uint16_t>((list[n] & ~0x3FF) | ((list[n] + by) & 0x3FF)); };
    // (looked for here, as the board takes the objects: before the frame, the screen's first picture would be missed)
    if (!g_shown) {
        return;
    }
    g_shown->video.edge = PanelEdge(*g_shown);
    if (g_shown->video.edge.line < 0) {
        return;
    }
    bool moved = false;
    for (int n = 0; n <= last; n += 4) {
        if (is(n, kOuter) && (list[n] & 0x3FF) < kLeft) {
            move(n, kOuterBy);
            moved = true;
        }
    }
    for (int n = 0; moved && n <= last && last + 8 <= 0x1000; n += 4) {
        if (is(n, kArm) && (list[n + 3] >> 8) == 0x43 && !(list[n + 3] & 0x60)) {
            std::copy_backward(list + n, list + last + 4, list + last + 8);
            last += 4;
            list[n + 2]++; // (the arm, without that column)
            list[n + 3] = static_cast<uint16_t>(list[n + 3] - 0x100);
            move(n, 16);
            list[n + 7] = static_cast<uint16_t>(list[n + 7] & 0xF0FF); // (and the column)
            move(n + 4, kMiddleBy);
            break;
        }
    }
}

void SeeThroughBeforeFrame(Machine &machine) {
    static constexpr auto kShadow = [](uint32_t tile, uint16_t attributes) {
        if (tile == 0x2FBD3 || (tile >= 0x2FBDE && tile <= 0x2FBE0) || tile == 0x2FBE3) {
            return true; // (the car's)
        }
        return (attributes & 0x1F) == xmvsf::kShadowSet && ((tile >= 0x1F1AA && tile <= 0x1F1C3) || tile == 0x1D334);
    };
    machine.video.seeThrough = FeatureOn("soft_shadows") ? +kShadow : nullptr;
    g_shown = &machine;
    machine.video.SetSmoothMeshes(FeatureOn("smooth_meshes"));
}

void RegisterSeeThrough() {
    // (Magneto: his rays and dots are drawn as they came, though parts of them look like a mesh)
    native_video::MeshTiles::LeftAlone() = {{0x37EF0, 0x3BC7F}};
    // The car Sabretooth is picked up in: its windshield's two bands of dots, straight from edge to edge and with no dot
    // loose, and the black corners of what hangs under it, there only to be lost in its shadow
    native_video::MeshTiles::ByHand() = {
        {0x2FB3A, 0, 0x001F, 0x0000, 1}, {0x2FB3A, 1, 0x000F, 0x0000, 1}, {0x2FB3B, 0, 0xC000, 0x0000, 1}, {0x2FB3B, 1, 0x8000, 0x0000, 1},
        {0x2FB5A, 9, 0x0007, 0x0000, 1}, {0x2FB5A, 10, 0x000F, 0x0000, 1}, {0x2FB5A, 11, 0x001F, 0x0000, 1}, {0x2FB5A, 12, 0x003E, 0x0000, 1},
        {0x2FB5A, 13, 0x003E, 0x0000, 1}, {0x2FB5A, 14, 0x007C, 0x0002, 1}, {0x2FB5A, 15, 0x00F8, 0x0000, 1}, {0x2FB5B, 9, 0xC000, 0x0000, 1},
        {0x2FB5B, 10, 0x8000, 0x0000, 1}, {0x2FB69, 11, 0x0001, 0x0000, 1}, {0x2FB69, 12, 0x0001, 0x0000, 1}, {0x2FB69, 13, 0x0003, 0x0000, 1},
        {0x2FB6A, 0, 0x01F0, 0x0008, 1}, {0x2FB6A, 1, 0x01F0, 0x0000, 1}, {0x2FB6A, 2, 0x03E0, 0x0000, 1}, {0x2FB6A, 3, 0x07C0, 0x0000, 1},
        {0x2FB6A, 4, 0x0F80, 0x0020, 1}, {0x2FB6A, 5, 0x0F80, 0x0000, 1}, {0x2FB6A, 6, 0x1F00, 0x0080, 1}, {0x2FB6A, 7, 0x3E00, 0x0000, 1},
        {0x2FB6A, 8, 0x3E00, 0x0000, 1}, {0x2FB6A, 9, 0x7C00, 0x0000, 1}, {0x2FB6A, 10, 0xF800, 0x0000, 1}, {0x2FB6A, 11, 0xF000, 0x0000, 1},
        {0x2FB6A, 12, 0xF000, 0x0000, 1}, {0x2FB6A, 13, 0xE000, 0x0000, 1}, {0x2FB6A, 15, 0x0001, 0x0000, 1}, {0x2FB6B, 4, 0x0003, 0x0000, 1},
        {0x2FB6B, 5, 0x000E, 0x0000, 1}, {0x2FB6B, 6, 0x001C, 0x0000, 1}, {0x2FB6B, 7, 0x0038, 0x0000, 1}, {0x2FB6B, 8, 0x00F0, 0x0000, 1},
        {0x2FB6B, 9, 0x01E0, 0x0000, 1}, {0x2FB6B, 10, 0x0380, 0x0000, 1}, {0x2FB6B, 11, 0x0F00, 0x0000, 1}, {0x2FB6B, 12, 0x1E00, 0x0000, 1},
        {0x2FB6B, 13, 0x3C00, 0x1000, 1}, {0x2FB6B, 14, 0xF000, 0x0000, 1}, {0x2FB6B, 15, 0xE000, 0x0000, 1}, {0x2FBAC, 1, 0x0000, 0x0040, 1},
        {0x2FBAC, 2, 0x0000, 0x0020, 1}, {0x2FBAC, 3, 0x0000, 0x0010, 1}, {0x2FBAC, 4, 0x0000, 0x0008, 1}, {0x2FBAC, 5, 0x0000, 0x0004, 1},
        {0x2FBAC, 6, 0x0000, 0x0002, 1}, {0x2FBAC, 7, 0x0000, 0x0001, 1}, {0x2FBAD, 8, 0x0000, 0x4000, 1}, {0x2FBAD, 9, 0x0000, 0x1000, 1},
        {0x2FBAD, 10, 0x0000, 0x0200, 1}, {0x2FBAD, 11, 0x0000, 0x0020, 1}, {0x2FBAF, 0, 0x0000, 0x0001, 1}, {0x2FBAF, 2, 0x0000, 0x0002, 1},
        {0x2FBAF, 3, 0x0000, 0x0004, 1}, {0x2FBAF, 4, 0x0000, 0x0008, 1}, {0x2FBAF, 5, 0x0000, 0x0010, 1}, {0x2FBAF, 6, 0x0000, 0x0020, 1},
        {0x2FBAF, 7, 0x0000, 0x0040, 1}, {0x2FBAF, 8, 0x0000, 0x0080, 1}, {0x2FBAF, 9, 0x0000, 0x0200, 1}, {0x2FBAF, 10, 0x0000, 0x0800, 1},
        {0x2FBAF, 11, 0x0000, 0x8000, 1}};
    TheGame().features.push_back({"soft_shadows", "Display", "See-through shadows",
                                  "The fighters' shadows (and Sabretooth's car's) are half see-through: the floor is seen under them. The board can only draw them solid.",
                                  kFeatureEnhanced});
    TheGame().features.push_back({"smooth_meshes", "Display", "Real transparency",
                                  "What the game draws as a mesh of dots, to look see-through, is drawn whole and really half see-through.",
                                  kFeatureEnhanced});
}

} // namespace cps2recomp
