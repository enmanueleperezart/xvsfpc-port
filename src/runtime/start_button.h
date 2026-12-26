// SPDX-License-Identifier: GPL-3.0-only
// The line under a title, PRESS START, says PRESS START BUTTON. The program's own strings have no room for the longer line
// everywhere, and it writes them as objects, a small letter each: the six that are missing are put in after the last one,
// and the whole line moves so that its middle stays where it was. Only a line in the middle of the picture: those over a
// player's side (in a fight, choosing a character) have their place and stay as they are.
#pragma once

#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace cps2recomp {

// small: the tile of the small letters' first (their code is added to it). list: four words an object; last: the last one's
inline void PressStartButton(uint16_t *list, int &last, uint32_t small) {
    static constexpr char kLine[] = "PRESS START", kMore[] = "BUTTON";
    static constexpr int kLetters = 11, kAdded = 6, kMiddle = 256; // (the picture's middle, as the objects count)
    const auto is = [&](int n, char letter) {
        const uint32_t tile = list[n + 2] | (static_cast<uint32_t>(list[n + 1] & 0x6000) << 3);
        return tile == small + static_cast<uint8_t>(letter) && !(list[n + 3] & 0xFF00);
    };
    const auto x = [&](int n) { return list[n] & 0x3FF; };
    for (int n = 0; n <= last - (kLetters - 1) * 4; n += 4) {
        // (in the list from the first letter to the last, or the other way)
        for (const int way : {1, -1}) {
            const auto at = [&](int letter) { return n + 4 * (way > 0 ? letter : kLetters - 1 - letter); };
            bool same = true;
            for (int k = 0; same && k < kLetters; k++) {
                same = (k == 5 || is(at(k), kLine[k])) && x(at(k)) == x(at(0)) + 8 * k && // (the space has a tile of its own)
                       list[at(k) + 1] == list[at(0) + 1];
            }
            const int middle = x(at(0)) + 44;
            if (!same || middle < kMiddle - 12 || middle > kMiddle + 12 || last + kAdded * 4 > 0x1000 - 8) {
                continue;
            }
            const int after = n + kLetters * 4, start = kMiddle - 72;
            uint16_t like[4];
            memcpy(like, &list[at(0)], sizeof(like));
            for (int k = 0; k < kLetters; k++) {
                list[at(k)] = static_cast<uint16_t>((list[at(k)] & ~0x3FF) | (start + 8 * k));
            }
            memmove(&list[after + kAdded * 4], &list[after], static_cast<size_t>(last + 4 - after) * sizeof(uint16_t));
            for (int k = 0; k < kAdded; k++) {
                uint16_t *to = &list[after + k * 4];
                memcpy(to, like, sizeof(like));
                to[0] = static_cast<uint16_t>((like[0] & ~0x3FF) | (start + 8 * (12 + k)));
                to[2] = static_cast<uint16_t>(small + static_cast<uint8_t>(kMore[k]));
            }
            last += kAdded * 4;
            n = after + kAdded * 4 - 4;
            break;
        }
    }
}

} // namespace cps2recomp
