// SPDX-License-Identifier: GPL-3.0-only
//
// X-Men vs. Street Fighter: what the console menu (runtime/console.h, port/console.h) needs to know of the game. Found
// by running it: the show with a coin put in, the character choice with its sounds traced, the two speeds compared.
#include "start_button.h"
#include "console.h"
#include "alternative.h"
#include "marvel.h"
#include "xmvsf.h"

#include "lift.h"
#include "machine.h"

#include <cstring>

namespace cps2recomp {

namespace {
    using namespace xmvsf;

    // The object tiles of the game's letters: small ones by their ASCII code, and the gold ones of the rankings
    constexpr uint32_t kSmall = 0x15400, kDigits = 0x155D0, kLetters = 0x155DA, kMarks = 0x155BA;
    // The sounds of the character choice (the queue's requests as it asks for them): the cursor, a character taken; and Start's
    constexpr uint8_t kSounds[] = {0x84, 0x82, 0x8E};
    // The round's speed: how often a frame is skipped (0 never, 0A turbo 1, 06 turbo 2), and whether it is, set from the
    // operator's setting as a round starts (00F242)
    constexpr uint32_t kTurbo = 0xFF5118, kTurboOn = 0xFF5119, kSpeedSetting = 0xFFFCFC, kDifficulty = 0xFFFCF2;

    void Request(uint16_t code, uint32_t with) {
        const uint16_t at = Ram16(kSoundQueueEnd) & kSoundQueueMask;
        SetRam32(kSoundQueue + at, code);
        SetRam32(kSoundQueue + at + 4, with);
        SetRam32(kSoundQueue + at + 8, 0);
        SetRam32(kSoundQueue + at + 12, 0);
        SetRam16(kSoundQueueEnd, static_cast<uint16_t>((at + 0x10) & kSoundQueueMask));
    }

    uint32_t Glyph(int font, char c) {
        if (c <= ' ' || c > '~') {
            return 0;
        }
        if (font == 0) {
            return kSmall + static_cast<uint8_t>(c);
        }
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 32);
        }
        if (c >= 'A' && c <= 'Z') {
            return kLetters + static_cast<uint32_t>(c - 'A');
        }
        if (c >= '0' && c <= '9') {
            return kDigits + static_cast<uint32_t>(c - '0');
        }
        return c == '!' ? kMarks : c == '-' ? kMarks + 12 : c == '.' ? kMarks + 13 : c == '/' ? kMarks + 14 : c == '?' ? 0x155CF : 0;
    }

    // "FREE PLAY", "INSERT COIN" and the title's lines say PRESS START, and the credits are not counted: the words are
    // data in the program ROM, each ending with @, changed in the copy the game reads
    void Words(bool ours) {
        static const struct {
            const char *was, *is;
        } kWords[] = {
            {"    FREE PLAY@", "  PRESS START@"},
            {"    INSERT COIN@", "    PRESS START@"},
            {"  INSERT COIN@", "  PRESS START@"},
            {"INSERT COIN@", "PRESS START@"},
            {"PUSH START BUTTON@", "   PRESS START   @"},
            {"PRESS 1 OR 2 START BUTTON@", "       PRESS START       @"},
            {" PRESS 1P START BUTTON@", "      PRESS START     @"},
            {" PRESS 2P START BUTTON@", "      PRESS START     @"},
            {"CREDIT  X@", "         @"},
            {"CREDITS X@", "         @"},
        };
        constexpr uint32_t kFrom = 0x4300, kTo = 0x4A00; // (where the program keeps them)
        struct Change {
            uint32_t at;
            size_t size;
            uint8_t was[2][32], is[32];
        };
        static std::vector<Change> changes;
        static bool found = false, now = false;
        if (!found) {
            found = true;
            for (const auto &word : kWords) {
                const size_t size = strlen(word.was);
                for (uint32_t at = kFrom; at + size < kTo; at++) {
                    if (memcmp(Program(at), word.was, size) == 0 &&
                        std::none_of(changes.begin(), changes.end(), [&](const Change &c) { return at >= c.at && at < c.at + c.size; })) {
                        Change c = {at, size, {}, {}};
                        memcpy(c.was[0], Program(at), size);
                        memcpy(c.was[1], ProgramOpcodes(at), size);
                        memcpy(c.is, word.is, size);
                        changes.push_back(c);
                    }
                }
            }
        }
        if (ours != now) {
            now = ours;
            for (const Change &c : changes) {
                memcpy(Program(c.at), ours ? c.is : c.was[0], c.size);
            }
        }
    }

    // The panel's large words are objects, a word each: its PRESS START in place of FREE PLAY and INSERT COIN, its middle
    // where theirs was
    void PanelWords(uint16_t *list, int &last) {
        PressStartButton(list, last, kSmall);
        constexpr uint16_t kPressStart = 0x5860, kFreePlay = 0x5867, kInsertCoin = 0x5870; // (of the second 65,536 tiles)
        constexpr int kWide = 7;
        for (int n = 0; n <= last; n += 4) {
            if ((list[n + 1] & 0x6000) == 0x2000 && (list[n + 2] == kFreePlay || list[n + 2] == kInsertCoin) && !(list[n + 3] & 0xF000)) {
                const int wide = ((list[n + 3] >> 8) & 0x0F) + 1;
                list[n] = static_cast<uint16_t>((list[n] & 0xE000) | ((list[n] + (wide - kWide) * 8) & 0x1FFF));
                list[n + 2] = kPressStart;
                list[n + 3] = static_cast<uint16_t>((list[n + 3] & 0x00FF) | ((kWide - 1) << 8));
            }
        }
    }

    // The viewer's and the colour editor's lair: Apocalypse with his head (xmvsf.h, kLairPieces)
    bool g_lairHead = false;
    int g_lairAcross = 0; // how far the scroll screen is from where the pieces' places are said for
    void LairHead(Machine &machine) {
        g_lairHead = marvel::ModelViewer() && Ram8(kStage) == 0 && Ram16(Player(1) + kCharacter) != 2 * kApocalypseNumber;
        if (!g_lairHead) {
            return;
        }
        g_lairAcross = static_cast<int16_t>(machine.cpsA[8] - kLairAcross); // (the second scroll screen's place across)
        const uint32_t colours = ProgramLong(kColourTable + kApocalypseNumber * 4);
        for (uint32_t n = kColoursInPalette; n < kPalettesInSet * kColoursInPalette; n++) {
            const uint32_t at = colours + n * 2;
            machine.Write16(kPaletteBuffer + kLairSet * 0x20u + n * 2,
                            static_cast<uint16_t>(0xF000 | (Program(at)[0] << 8) | Program(at)[1]));
        }
    }
    void AddLairHead(uint16_t *list, int &last) {
        constexpr int kWords = 0x1000;
        for (const LairPiece &p : kLairPieces) {
            const int x = p.x - g_lairAcross;
            if (last + 8 >= kWords || x < 0 || x >= 0x1000) {
                continue;
            }
            last += 4;
            list[last] = static_cast<uint16_t>(0xC000 | x);
            list[last + 1] = static_cast<uint16_t>(0x2000 | p.y);
            list[last + 2] = p.tile;
            list[last + 3] = p.attributes;
        }
    }

    ConsoleGame g_console;
} // namespace

void ClawIntoPanel(uint16_t *list, int &last); // see_through.cpp

void ConsoleBeforeFrame(Machine &machine) {
    const bool on = FeatureOn("console_menu") && !OnlinePlay();
    Words(on);
    LairHead(machine);
    machine.video.objectsTaken = !on ? +ClawIntoPanel : +[](uint16_t *list, int &last) {
        ClawIntoPanel(list, last);
        PanelWords(list, last);
        if (g_lairHead) {
            AddLairHead(list, last);
        }
    };
    // (the title that waits for Start: the count of credits is not drawn, nor its other words under the menu)
    static constexpr auto kCount = [](uint32_t tile, uint16_t) { return tile >= kSmall + '0' && tile <= kSmall + '9'; };
    static constexpr auto kAllWords = [](uint32_t tile, uint16_t) { return tile > kSmall && tile < kSmall + 0x80; };
    static bool mine = false;
    const bool hide = on && g_console.coinsNeeded && g_console.coinTitle();
    if (hide) {
        machine.video.hideObject = g_console.menuShown ? +kAllWords : +kCount;
    } else if (mine) {
        machine.video.hideObject = nullptr;
    }
    mine = hide;
}

// The lair's middle scroll screen is Apocalypse himself, whose pose is in his record (0715B2 looks it up). He is taken to
// be player 2 when nobody is him, which only a stage chosen by the port brings (the menu's Stage, the model viewer, the
// colour editor), and a byte that is something else to another character (Rogue) then took the screen from anywhere: he
// stands as he does in his first pose.
void RegisterLair() {
    AddHook(HookAt(At(0x0715B2)), "LairPose", [](M68K &c) {
        const uint32_t player = c.a[4] & 0xFFFFFF, screen = c.a[6] & 0xFFFFFF;
        constexpr uint16_t kApocalypse = 8 * 2;
        if (Ram16(player + kCharacter) == kApocalypse) {
            return false;
        }
        const uint32_t pose = ProgramLong(At(0x0716EA)); // (where the screen is in the video memory, and how far down)
        SetRam16(0xFF5442, static_cast<uint16_t>(pose >> 16));
        // (the game takes his height above the floor off it too: here that is another's, who jumps, or hovers up and down)
        const int down = Ram16(0xFF5350) - Ram16(0xFF5394) + Ram16(screen + 0x54) +
                         static_cast<int>(pose & 0xFFFF);
        SetRam16(screen + 0x10, static_cast<uint16_t>(down));
        Return(c);
        return true;
    });
}

void RegisterConsole() {
    RegisterLair();
    ConsoleGame &c = g_console;
    c.booted = [] { return Ram16(kSoundQueueEnd) != 0 || Ram8(kShowStep) != 0; };
    c.playing = [] { return Ram8(kPlaying) != 0; };
    c.playersIn = [] { return static_cast<int>(Ram8(kPlayersIn) & 3); };
    c.coinTitle = [] { return Ram8(kPlaying) == 0 && Ram8(kCredits) != 0; };
    c.fighting = [] { return Ram8(kPlaying) != 0 && Ram16(kGameStep) == kGameMatch && Ram8(kFight) == kFighting; };
    c.versusOver = [] { return Ram8(kPlaying) != 0 && Ram16(kGameStep) != kGameMatch && (Ram8(kPlayersIn) & 3) != 3; };
    c.credits = [](int count) { SetRam8(kCredits, static_cast<uint8_t>(count)); };
    // (00BA9C: the place in the table of stages, taken from the random numbers when a game begins; 001608: those)
    c.shuffle = [](uint32_t with) { SetRam16(0xFF545A, static_cast<uint16_t>((with * 40503u >> 4) | 1)); };
    c.glyph = Glyph;
    c.sound = [](Machine &, ConsoleGame::Sound sound) { Request(kSounds[sound], 0x1000); };
    c.tune = [](Machine &, int code) {
        Request(0xFF05, 0);
        if (code) {
            Request(static_cast<uint16_t>(code), 0);
        }
    };
    // (000B04: the queue's oldest request written to the sound CPU's memory, if it has taken the last)
    c.forgetSounds = [] { SetRam16(0xFF2644, Ram16(kSoundQueueEnd)); };
    c.soundsAsked = [] { return Ram16(kSoundQueueEnd); };
    c.forgetSoundsFrom = [](uint16_t end) {
        const int next = Ram16(0xFF2644), now = Ram16(kSoundQueueEnd);
        // (one of them may have been handed over already: then up to there)
        const bool past = ((next - end) & kSoundQueueMask) <= ((now - end) & kSoundQueueMask);
        SetRam16(kSoundQueueEnd, past ? static_cast<uint16_t>(next) : end);
    };
    c.soundWhileStopped = [](Machine &machine) {
        constexpr uint32_t kNext = 0xFF2644;
        static constexpr uint8_t kPlaces[12] = {0x07, 0x09, 0x01, 0x03, 0x05, 0x0D, 0x0F, 0x11, 0x17, 0x19, 0x13, 0x15};
        const uint16_t at = Ram16(kNext);
        if (at == Ram16(kSoundQueueEnd) || machine.Read8(0x61801F) != 0xFF) {
            return;
        }
        for (uint32_t n = 0; n < 12; n++) {
            machine.Write8(0x618000 + kPlaces[n], Ram8(kSoundQueue + at + n));
        }
        SetRam16(kNext, static_cast<uint16_t>((at + 0x10) & kSoundQueueMask));
        machine.Write8(0x61801F, 0);
    };
    c.difficulty = [](int level) { SetRam8(kDifficulty, static_cast<uint8_t>(level)); };
    c.speedSetting = [](int choice) { SetRam8(kSpeedSetting, static_cast<uint8_t>(choice ? choice - 1 : 4)); };
    c.speed = [] { return !Ram8(kTurboOn) ? 0 : Ram8(kTurbo) == 6 ? 2 : 1; };
    c.setSpeed = [](int speed) {
        SetRam8(kSpeedSetting, static_cast<uint8_t>(speed));
        SetRam8(kTurbo, speed == 0 ? 0 : speed == 1 ? 0x0A : 0x06);
        SetRam8(kTurboOn, speed != 0);
    };
    c.health = [](int player) { return Ram8(Player(player) + 0x220) * 0x1000 + static_cast<int16_t>(Ram16(Player(player) + kHealth)); };
    TheGame().console = &g_console;
    TheGame().features.push_back({"console_menu", "Game", "Console menu",
                                  "The game as on a home console: Start puts a coin in and shows the title, Start again opens a menu "
                                  "(Arcade, Versus, Training, Colour edit, Option), and Start in a fight pauses it.",
                                  kFeatureEnhanced});
}

} // namespace cps2recomp
