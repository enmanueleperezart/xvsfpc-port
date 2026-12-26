// SPDX-License-Identifier: GPL-3.0-only
// The icon made from the player's own ROM set: the portrait(s) the game shows as a fighter is chosen, in this
// project's frame. Nothing of the game's is in this source: rom_icon_recipe.h only says where in the ROMs the tiles and
// their colours are. A set with other data there (its checksum) has none, and the program keeps assets/icon's.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace port {

struct RomIcon {
    static constexpr int kSize = 1024;
    std::vector<uint32_t> pixels; // (kSize x kSize, 0xAABBGGRR; empty: none)
    explicit operator bool() const { return !pixels.empty(); }
};

// Made once, when the ROM set has been read (program: as data, big-endian words; graphics: as the board draws them)
void MakeRomIcon(const std::vector<uint8_t> &program, const std::vector<uint8_t> &graphics);
const RomIcon &TheRomIcon();
// ... size x size (mac: with the margin and the shadow of macOS's icons)
std::vector<uint32_t> RomIconAt(int size, bool mac);
// NAME.icns, NAME.ico and NAME.png, for the build scripts (--make-icon)
bool WriteRomIcon(const std::string &name);
bool WriteRomIconPng(const std::string &file, int size);

} // namespace port
