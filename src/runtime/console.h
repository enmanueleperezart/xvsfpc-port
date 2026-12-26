// SPDX-License-Identifier: GPL-3.0-only
// Part of cps2recomp (a change to it: a home console's menus round an arcade game).
//
// What a game's sources tell the port's console menu (port/console.h) of the game: where it is, how a coin, a game and
// a match are started, its letters in the graphics ROMs, its sounds. A game that has none (Game::console null) has no
// such menu.
#pragma once

#include <cstdint>
#include <vector>

namespace cps2recomp {

class Machine;

struct ConsoleGame {
    // --- where the game is ---
    bool (*booted)() = nullptr;    // (the board's start-up is over: a coin is taken)
    bool (*playing)() = nullptr;   // (a game has been begun)
    int (*playersIn)() = nullptr;  // (bit 0 player 1, bit 1 player 2)
    bool (*coinTitle)() = nullptr; // (the title that waits for Start, a coin being in)
    bool (*fighting)() = nullptr;  // (a round is being fought: it can be paused)
    bool (*versusOver)() = nullptr; // (a match of two is over and the game would go on with its winner alone)
    void (*credits)(int count) = nullptr;
    // While the menu keeps the front of the game (the show, the title), Start needs a coin, which the menu puts in
    bool coinsNeeded = false;
    bool menuShown = false; // (the menu is over the title: its own words are not drawn)
    void (*shuffle)(uint32_t with) = nullptr; // (the first stage of a game taken at random: the board has just started, always alike)
    int settling = 0; // (frames the model viewer's picture is still the fight's, after it has got to one: not to be shown)
    bool loading = false;    // (what was chosen in the colour editor is still on its way: the last is shown)
    uint16_t (*soundsAsked)() = nullptr; // (where the queue of sounds asked for ends)
    void (*forgetSoundsFrom)(uint16_t end) = nullptr; // (those asked for since it ended there, not yet handed over)
    void (*forgetSounds)() = nullptr; // (the sounds the game has asked for and not yet handed over)
    bool panelShown = false; // (the colour editor's panel is in the picture last made)
    // --- the letters: 16x16 tiles of the graphics ROMs. font 0: small, 8 pixels across; 1: large, 16 ---
    uint32_t (*glyph)(int font, char letter) = nullptr; // (0: none, a space)
    const std::vector<uint8_t> *graphics = nullptr; // (those ROMs, given by the port)
    // --- the sounds: the game's own requests, sixteen bytes; and one given to the sound board with the game stopped ---
    enum Sound { kMove, kChoose, kStartSound };
    void (*sound)(Machine &machine, Sound sound) = nullptr;
    void (*tune)(Machine &machine, int code) = nullptr; // (0: silence)
    int (*characterTune)(int character) = nullptr; // (the colour editor's, where a round's is its stage's; 0: as the game has it)
    void (*soundWhileStopped)(Machine &machine) = nullptr; // (the oldest request handed over, as the game's loop does)
    // --- settings that take effect at once ---
    void (*difficulty)(int level) = nullptr; // (0-7)
    void (*speedSetting)(int choice) = nullptr; // (0 the players choose, 1-3 a speed: from the next game on)
    int (*speed)() = nullptr;                // (0-2, as the round being fought has it)
    void (*setSpeed)(int speed) = nullptr;
    int (*health)(int player) = nullptr; // (of the character on point, with which it is above: a drop shakes the gamepad)
};

} // namespace cps2recomp
