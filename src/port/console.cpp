// SPDX-License-Identifier: GPL-3.0-only
// Part of cps2recomp (a change to it: a home console's menus round an arcade game). See console.h.

#include "console.h"

#include "controls.h"
#include "port.h"

#include "../fight/colours.h"
#include "../runtime/console_letters.h"
#include "../runtime/game.h"

#include <algorithm>
#include <cstring>

namespace port {

using namespace cps2recomp;
using namespace cps2recomp::letters;

namespace {
    constexpr uint16_t kSticks = kUp | kDown | kLeft | kRight, kPunches = kPunch1 | kPunch2 | kPunch3, kKicks = kKick1 | kKick2 | kKick3;
    constexpr uint16_t kButtonsAll = kPunches | kKicks;
    constexpr int kRepeatFirst = 24, kRepeatEvery = 6; // (frames a direction is held before it goes again)

    // A feature with choices, one on or back (the last and the first joined)
    void Turn(const char *name, int by, int count) {
        SetFeatureValue(name, (std::clamp(FeatureSetting(name), 0, count - 1) + (by < 0 ? count - 1 : 1)) % count);
    }
    const char *OnOff(bool on) {
        return on ? "ON" : "OFF";
    }
    bool Has(const char *name) {
        return std::any_of(TheGame().features.begin(), TheGame().features.end(), [&](const Feature &f) { return !strcmp(f.name, name); });
    }
    std::string Upper(std::string text) {
        for (char &c : text) {
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        }
        return text;
    }

    // Button config.'s rows: the port's own actions (bindings.h, kBoundActions) by name
    struct Button {
        const char *action, *label;
    };
    constexpr Button kButtonRows[] = {{"lp", "L.PUNCH"}, {"mp", "M.PUNCH"}, {"hp", "H.PUNCH"},     {"lk", "L.KICK"},      {"mk", "M.KICK"},
                                      {"hk", "H.KICK"},  {"ppp", "ALL PUNCHES"}, {"kkk", "ALL KICKS"}, {"start", "START"}};
    constexpr int kButtonCount = static_cast<int>(std::size(kButtonRows));
    int ActionOf(const Controls &controls, int row) {
        for (int n = 0; n < controls.Actions(); n++) {
            if (!strcmp(controls.Name(n), kButtonRows[row].action)) {
                return n;
            }
        }
        return -1;
    }
    std::string ShortPad(const PadInput &input) {
        const std::string label = Controls::PadLabel(input);
        if (label == "no button") {
            return "---";
        }
        const size_t end = label.find(" (");
        std::string text = Upper(end == std::string::npos ? label : label.substr(0, end));
        return text == "LEFT STICK CLICK" ? "L3" : text == "RIGHT STICK CLICK" ? "R3" : text;
    }
} // namespace

void RegisterConsoleFeatures() {
    if (!TheGame().console) {
        return;
    }
    TheGame().features.push_back({"audio_output", "Sound", "Output", "Stereo, or both sides the same.", 0, {"Stereo", "Mono"}});
    TheGame().features.push_back({"vibration", "Game", "Vibration", "The gamepad shakes when its player's character is hit."});
}

bool Console::On(const Port &port) {
    return TheGame().console && FeatureOn("console_menu") && !port.net && !port.opt.online && !port.matches.playing &&
           port.opt.moviePlay.empty() && !port.opt.autoPlay && MultiGame().empty();
}

void Console::Play(Port &port, int sound) const {
    TheGame().console->sound(*port.machine, static_cast<ConsoleGame::Sound>(sound));
}

void Console::Go(Page page, int row) {
    m_page = page;
    m_row = row;
}

unsigned Console::Edges(const uint16_t *pads, int &player) {
    const uint16_t both = pads[0] | pads[1];
    if (m_settle) {
        m_was = both;
        m_wasOf[0] = pads[0];
        m_wasOf[1] = pads[1];
        m_settle = both != 0;
        return 0;
    }
    uint16_t pressed = both & ~m_was;
    player = (pads[1] & ~m_wasOf[1]) && !(pads[0] & ~m_wasOf[0]) ? 1 : 0;
    if ((both & kSticks) && (both & kSticks) == (m_was & kSticks)) {
        if (++m_held >= kRepeatFirst && (m_held - kRepeatFirst) % kRepeatEvery == 0) {
            pressed |= both & kSticks;
            player = pads[0] & kSticks ? 0 : 1;
        }
    } else {
        m_held = 0;
    }
    m_was = both;
    m_wasOf[0] = pads[0];
    m_wasOf[1] = pads[1];
    return pressed;
}

// A game begun, from the title that waits for Start
void Console::Begin(Port &port, Mode mode, int player) {
    m_mode = mode;
    m_gone = 0;
    m_kept.clear();
    if (mode == Mode::Training || mode == Mode::Colours) {
        const char *name = mode == Mode::Training ? "training_start" : "colours_edit";
        Go(Page::None);
        m_ask = Ask::None;
        TheGame().console->coinsNeeded = false;
        for (size_t n = 0; n < TheGame().commands.size(); n++) {
            if (!strcmp(TheGame().commands[n].name, name)) {
                port.RunCommand(n);
            }
        }
    } else {
        Go(Page::None);
        m_ask = Ask::Start;
        m_askFrames = 0;
        TheGame().console->shuffle(static_cast<uint32_t>(port.tick));
        m_askPlayer = player;
    }
    m_settle = true;
}

// Back to the title and its menu: the board started again, unseen, a coin put in
void Console::Leave(Port &port) {
    Go(Page::None);
    m_underRow = m_mode == Mode::None ? 0 : static_cast<int>(m_mode) - 1; // (the menu's row, to come back to)
    m_mode = Mode::None;
    m_ask = Ask::ToTitle;
    m_askFrames = 0;
    EndSessionFeatures();
    SetFeature("training_mode", false);
    port.EarlySettle();
    port.machine->Reset();
    SetFastForward(true);
}

std::vector<Console::Row> Console::Rows(const Port &port) const {
    const ConsoleGame &game = *TheGame().console;
    std::vector<Row> rows;
    const auto choose = [&](const char *label, std::function<void(Port &, int)> run, const char *value = "") {
        rows.push_back({label, value, -1, 0, std::move(run), true});
    };
    const auto choice = [&](const char *label, const char *feature, std::vector<const char *> names) {
        if (Has(feature)) {
            const int count = static_cast<int>(names.size());
            rows.push_back({label, names[static_cast<size_t>(std::clamp(FeatureSetting(feature), 0, count - 1))], -1, 0,
                            [feature, count](Port &, int by) { Turn(feature, by, count); }});
        }
    };
    const auto difficulty = [&](const char *label) {
        // (0: as the board is set, which is Normal, the second)
        const int set = FeatureSetting("board_difficulty"), level = set > 0 ? set : 2;
        rows.push_back({label, "", level, 8, [level](Port &, int by) {
                            const int now = by < 0 ? (level > 1 ? level - 1 : 8) : level % 8 + 1;
                            SetFeatureValue("board_difficulty", now);
                            TheGame().console->difficulty(now - 1);
                        }});
    };
    const auto screenAndButtons = [&](const char *value) {
        choose("SCREEN SETUP", [this](Port &, int) {
            auto *me = const_cast<Console *>(this);
            me->m_under = m_page;
            me->m_underRow = m_row;
            me->Go(Page::Screen);
        }, value);
        choose("BUTTON CONFIG.", [this](Port &, int) {
            auto *me = const_cast<Console *>(this);
            me->m_under = m_page;
            me->m_underRow = m_row;
            me->Go(Page::Buttons);
        }, value);
    };
    auto *me = const_cast<Console *>(this);
    switch (m_page) {
    case Page::Main:
        choose("ARCADE", [me](Port &p, int) { me->Begin(p, Mode::Arcade, me->m_askPlayer); });
        choose("VERSUS", [me](Port &p, int) { me->Begin(p, Mode::Versus, 0); });
        choose("TRAINING", [me](Port &p, int) { me->Begin(p, Mode::Training, 0); });
        choose("COLOR EDIT", [me](Port &p, int) { me->Begin(p, Mode::Colours, 0); });
        choose("OPTION", [me](Port &, int) { me->Go(Page::Option); });
        choose("EXIT", [me](Port &, int) { me->m_quitAsked = true; });
        break;
    case Page::Option: {
        difficulty("DIFFICULTY");
        rows.push_back({"TIME LIMIT", OnOff(!FeatureOn("infinite_time")), -1, 0, [](Port &, int) { SetFeature("infinite_time", !FeatureOn("infinite_time")); }});
        // (the board's: normal, turbo 1, turbo 2; or as it is set, the players choosing)
        const int speed = std::clamp(FeatureSetting("board_speed"), 0, 3);
        rows.push_back({"GAME SPEED", speed ? "" : "PLAYER SELECT", speed ? speed : -1, 3, [speed](Port &, int by) {
                            const int now = (speed + (by < 0 ? 3 : 1)) % 4;
                            SetFeatureValue("board_speed", now);
                            TheGame().console->speedSetting(now);
                        }});
        screenAndButtons("PRESS A BUTTON");
        choice("AUDIO", "audio_output", {"STEREO", "MONO"});
        const int songs = static_cast<int>(TheGame().songs.size());
        if (songs) {
            char number[8];
            snprintf(number, sizeof(number), "%02d", m_song);
            rows.push_back({"SOUND TEST", number, -1, 0, [me, songs](Port &p, int by) {
                                if (by) {
                                    me->m_song = (me->m_song + by + songs) % songs;
                                } else {
                                    TheGame().console->tune(*p.machine, TheGame().songs[static_cast<size_t>(me->m_song)].number);
                                    me->m_songPlays = true;
                                }
                            }});
        }
        rows.push_back({"VIBRATION", OnOff(FeatureOn("vibration")), -1, 0, [me](Port &, int) {
                            SetFeature("vibration", !FeatureOn("vibration"));
                            me->shake[0] = me->shake[1] = FeatureOn("vibration") ? 250 : 0;
                        }});
        break;
    }
    case Page::Screen:
        rows.push_back({"FULL SCREEN", OnOff(fullScreen), -1, 0, [me](Port &, int) { me->m_fullScreenAsked = true; }});
        choice("SCREEN SHAPE", "display_shape", {"4:3", "SQUARE PIXELS", "FILL"});
        choice("SCALING", "display_scaling", {"SHARP", "WHOLE PIXELS", "SMOOTH"});
        choice("WINDOW SIZE", "window_size", {"3X", "2X", "4X", "5X", "6X"});
        choice("VSYNC", "display_vsync", {"OFF", "ON"});
        choice("WIDESCREEN", "widescreen", {"OFF", "ON"});
        choice("SOFT SHADOWS", "soft_shadows", {"OFF", "ON"});
        choice("TRANSPARENCY", "smooth_meshes", {"OFF", "ON"});
        choose("DEFAULT", [](Port &, int) {
            for (const char *name : {"display_shape", "display_scaling", "window_size", "display_vsync", "widescreen"}) {
                if (Has(name)) {
                    SetFeatureValue(name, 0);
                }
            }
            SetFeatureValue("soft_shadows", 1);
            SetFeatureValue("smooth_meshes", 1);
        });
        break;
    case Page::Buttons:
        rows.push_back({"", m_padNames ? "GAMEPAD" : "KEYBOARD", -1, 0, [me](Port &, int) { me->m_padNames = !me->m_padNames; }});
        for (int n = 0; n < kButtonCount; n++) {
            rows.push_back({kButtonRows[n].label, "", -1, 0, [me](Port &, int by) {
                                if (by) {
                                    me->m_column ^= 1;
                                } else {
                                    me->m_listening = true;
                                }
                            }});
        }
        rows.push_back({"DEFAULT", "", -1, 0, [me](Port &p, int by) {
                            if (by) {
                                me->m_column ^= 1;
                            } else if (p.menu.controls) {
                                p.menu.controls->Reset(me->m_column);
                            }
                        }});
        break;
    case Page::PauseMenu:
        rows.push_back({"GAME SPEED", "", game.speed() + 1, 3, [&game](Port &, int by) { game.setSpeed((game.speed() + (by < 0 ? 2 : 1)) % 3); }});
        if (m_mode == Mode::Training) {
            choice("2P ACTION", "dummy_does", {"2P CONTROLS", "STAND", "CROUCH", "JUMP"});
            choice("LIFE RECOVERY", "health_refill", {"OFF", "ON"});
        } else if (m_mode != Mode::Versus) {
            difficulty("CPU DIFFICULTY");
        }
        screenAndButtons("");
        if (m_mode == Mode::Training || m_mode == Mode::Versus) {
            choose("PLAYER SELECT", [me](Port &p, int) {
                const Mode mode = me->m_mode;
                if (mode == Mode::Training) {
                    me->Begin(p, mode, 0);
                } else {
                    // (the title again, unseen, and both in from there)
                    me->Leave(p);
                    me->m_mode = mode;
                }
            });
        }
        choose("EXIT GAME", [me](Port &p, int) { me->Leave(p); });
        break;
    default: break;
    }
    return rows;
}

void Console::Press(Port &port, unsigned pressed, int player) {
    const std::vector<Row> rows = Rows(port);
    const int count = static_cast<int>(rows.size());
    if (!count) {
        return;
    }
    m_row = std::clamp(m_row, 0, count - 1);
    if (m_page == Page::Buttons && (pressed & (kSticks | kButtonsAll)) && player != m_column && port.pad[1]) {
        m_column = player; // (each player's own)
    }
    const bool menu = m_page == Page::Main;
    if (pressed & (kUp | kDown)) {
        m_row = (m_row + (pressed & kUp ? count - 1 : 1)) % count;
        Play(port, ConsoleGame::kMove);
        return;
    }
    const Row &row = rows[static_cast<size_t>(m_row)];
    if (pressed & (kLeft | kRight)) {
        if (!row.chooses && row.change) {
            row.change(port, pressed & kLeft ? -1 : 1);
            Play(port, ConsoleGame::kMove);
        }
        return;
    }
    const bool back = (pressed & kKick2) || (!menu && (pressed & kStart));
    if (back) {
        if (m_songPlays) {
            TheGame().console->tune(*port.machine, 0);
            m_songPlays = false;
        }
        Play(port, ConsoleGame::kChoose);
        switch (m_page) {
        case Page::Main: Go(Page::None); break;
        case Page::Option: Go(Page::Main, 4); break;
        case Page::Screen:
        case Page::Buttons: Go(m_under, m_underRow); break;
        case Page::PauseMenu: Go(pressed & kStart ? Page::None : Page::Pause); break;
        default: break;
        }
        m_settle = true;
        return;
    }
    if ((pressed & (kButtonsAll | kStart)) && row.change) {
        const bool test = row.label == "SOUND TEST";
        if (!test) {
            Play(port, menu && m_row < 4 ? ConsoleGame::kStartSound : ConsoleGame::kChoose);
        }
        m_askPlayer = player;
        row.change(port, row.chooses || test || m_page == Page::Buttons ? 0 : 1);
        if (m_page == Page::Buttons && m_row == 0) {
            return;
        }
        m_settle = true;
    }
}

bool Console::Stopped(Port &port) {
    if (!On(port)) {
        if (TheGame().console) {
            TheGame().console->coinsNeeded = false;
        }
        Go(Page::None);
        m_mode = Mode::None;
        m_ask = Ask::None;
        m_listening = false;
        return false;
    }
    const bool paused = m_page == Page::Pause || m_page == Page::PauseMenu ||
                        ((m_page == Page::Screen || m_page == Page::Buttons) && m_under == Page::PauseMenu);
    if (!paused) {
        return false;
    }
    if (!TheGame().console->fighting()) {
        Go(Page::None); // (a state loaded, the board reset from the in-game menu)
        return false;
    }
    int player = 0;
    if (const unsigned pressed = m_listening ? 0 : Edges(port.pad, player)) {
        if (m_page != Page::Pause) {
            Press(port, pressed, player);
        } else if (pressed & kStart) {
            Go(Page::None);
            m_settle = true;
        } else if (pressed & kButtonsAll) {
            Play(port, ConsoleGame::kChoose);
            Go(Page::PauseMenu);
            m_settle = true;
        }
    }
    if (FastForward()) {
        return false; // (left for the title)
    }
    TheGame().console->soundWhileStopped(*port.machine);
    port.machine->RunSoundAlone();
    return true;
}

void Console::Frame(Port &port, uint16_t *pads) {
    if (!On(port)) {
        return;
    }
    ConsoleGame &game = *TheGame().console;
    game.graphics = &port.roms.graphics;
    const bool playing = game.playing();
    // Another mode than this menu's own (chosen in the in-game menu), or a session's start: the game is let be
    const bool other = (m_mode == Mode::Training || m_mode == Mode::Colours) ||
                       (FastForward() && m_ask != Ask::ToTitle) || port.TakenElsewhere();
    game.coinsNeeded = !playing && !other;
    game.menuShown = m_page != Page::None;
    game.panelShown = false;
    uint16_t given[2] = {0, 0};

    if (m_ask == Ask::ToTitle) {
        // (a coin as soon as the board takes one, then the menu over the title)
        m_askFrames++;
        pads[0] = pads[1] = 0;
        if (game.coinTitle()) {
            SetFastForward(false);
            m_ask = Ask::None;
            m_settle = true;
            if (m_mode == Mode::Versus) {
                Begin(port, Mode::Versus, 0);
            } else {
                Go(Page::Main, m_underRow);
            }
        } else if (m_askFrames > 6000) {
            SetFastForward(false);
            m_ask = Ask::None;
        } else if (game.booted() && m_askFrames % 32 < 6) {
            pads[0] = kCoin;
        }
        return;
    }
    if (m_mode == Mode::Arcade || m_mode == Mode::Versus) {
        if (!playing && m_ask != Ask::Start) {
            if (++m_gone > 30) { // (the game is over: the show again)
                m_mode = Mode::None;
                game.credits(0);
            }
        } else {
            m_gone = 0;
        }
    } else if ((m_mode == Mode::Training || m_mode == Mode::Colours) && !playing && !FastForward()) {
        if (++m_gone > 600) {
            m_mode = Mode::None;
        }
    } else if (playing) {
        m_gone = 0;
    }
    if (m_ask == Ask::Start) {
        // (Start as the board would have it: pressed, let go, and again until the player is in; then the other's, for a match
        // of two)
        m_askFrames++;
        const int in = game.playersIn();
        const int want = m_mode == Mode::Versus ? 3 : 1 << m_askPlayer;
        if (playing && (in & want) == want) {
            m_ask = Ask::None;
            game.credits(0);
        } else {
            const int next = playing && m_mode == Mode::Versus ? ((in & 1) ? 1 : 0) : m_askPlayer;
            if (m_askFrames % 40 < 6 && m_askFrames > 2) {
                given[next] = kStart;
            }
        }
        pads[0] = given[0];
        pads[1] = given[1];
        return;
    }
    if (m_mode == Mode::Versus && game.versusOver()) {
        // (on the board the winner would go on with its team: here both choose again)
        Leave(port);
        m_mode = Mode::Versus;
        pads[0] = pads[1] = 0;
        return;
    }

    if (!playing && !other) {
        // The front of the game
        if (m_coin > 0) {
            m_coin--;
            pads[0] = kCoin;
            pads[1] = 0;
            return;
        }
        if (m_listening) {
            pads[0] = pads[1] = 0;
            return;
        }
        int player = 0;
        const unsigned pressed = Edges(pads, player);
        const bool title = game.coinTitle();
        if (!title) {
            Go(Page::None);
            if ((pressed & kStart) && game.booted()) {
                m_coin = 6;
            }
        } else if (m_page == Page::None) {
            if (pressed & kStart) {
                m_askPlayer = player;
                Play(port, ConsoleGame::kChoose);
                Go(Page::Main);
            }
        } else if (pressed) {
            Press(port, pressed, player);
        }
        // (a coin of the player's own is the board's; nothing else reaches it)
        pads[0] &= kCoin;
        pads[1] &= kCoin;
        return;
    }

    // A game being played: Start stops it (with light punch held it is the board's: the taunt)
    const uint16_t held[2] = {pads[0], pads[1]};
    int player = 0;
    const unsigned pressed = Edges(held, player);
    if (m_mode != Mode::Colours && !FastForward() && game.fighting()) {
        for (int n = 0; n < 2; n++) {
            const bool in = (game.playersIn() >> n) & 1;
            if (in && (held[n] & kStart) && !(held[n] & kPunch1)) {
                pads[n] &= static_cast<uint16_t>(~kStart);
                if (pressed & kStart) {
                    m_pausedBy = m_mode == Mode::Training ? 0 : n;
                    Go(Page::Pause);
                    m_settle = true;
                }
            }
            const int health = game.health(n);
            if (FeatureOn("vibration") && in && m_health[n] >= 0 && health < m_health[n] && health / 0x1000 == m_health[n] / 0x1000) {
                shake[n] = 120 + std::min(m_health[n] - health, 40) * 8;
            }
            m_health[n] = health;
        }
    } else {
        m_health[0] = m_health[1] = -1;
        if (m_mode == Mode::Colours && playing && !FastForward() && (pressed & kStart)) {
            Leave(port); // (the colour editor: Start goes back to the menu)
            pads[0] = pads[1] = 0;
        }
    }
}

bool Console::Listen(Port &port, const SDL_Event &event) {
    if (!m_listening) {
        return false;
    }
    const int action = port.menu.controls && m_row >= 1 && m_row <= kButtonCount ? ActionOf(*port.menu.controls, m_row - 1) : -1;
    if (action < 0) {
        m_listening = false;
        return false;
    }
    bool taken = false;
    std::string said;
    const Controls::Heard heard = port.menu.controls->Listen(event, m_column, action, taken, said);
    if (heard == Controls::Heard::Bound || heard == Controls::Heard::Cleared) {
        m_padNames = event.type != SDL_EVENT_KEY_DOWN;
    }
    if (heard != Controls::Heard::Nothing && heard != Controls::Heard::Refused) {
        m_listening = false;
        m_settle = true;
    }
    return taken;
}

void Console::Sound(std::vector<int16_t> &sound) const {
    if (!TheGame().console || FeatureValue("audio_output") != 1) {
        return;
    }
    for (size_t n = 0; n + 1 < sound.size(); n += 2) {
        sound[n] = sound[n + 1] = static_cast<int16_t>((sound[n] + sound[n + 1]) / 2);
    }
}

const char *Console::Title() const {
    switch (m_page) {
    case Page::Option: return "OPTION";
    case Page::Screen: return "SCREEN SETUP";
    case Page::Buttons: return "BUTTON CONFIG.";
    case Page::PauseMenu: return "PAUSE MENU";
    default: return "";
    }
}

void Console::Draw(const Port &port, uint32_t *pixels, int width, int height) const {
    if (m_ask == Ask::ToTitle && On(port)) {
        std::fill_n(pixels, static_cast<size_t>(width) * height, 0xFF000000u); // (the board starting again is not seen)
        return;
    }
    const bool editing = m_mode == Mode::Colours && colours::EditorAnimation();
    if ((editing || m_mode == Mode::Training) && On(port) && !port.menu.IsOpen()) {
        // (nor is the way to the training round or to the colour editor: black, or the editor as it last was)
        const size_t size = static_cast<size_t>(width) * height;
        if (editing && TheGame().console->panelShown) {
            m_kept.assign(pixels, pixels + size);
        } else if (editing && m_kept.size() == size) {
            std::copy(m_kept.begin(), m_kept.end(), pixels);
        } else if (editing || FastForward()) {
            std::fill_n(pixels, size, 0xFF000000u);
        }
    }
    if (m_page == Page::None || !On(port) || port.menu.IsOpen() || width < Video::kWidth) {
        return;
    }
    const std::vector<uint8_t> &letters = port.roms.graphics;
    const Canvas canvas{pixels, width, height, (width - Video::kWidth) / 2};
    const bool paused = m_page == Page::Pause || m_page == Page::PauseMenu || m_under == Page::PauseMenu;
    canvas.Dim(m_page == Page::Main || !paused ? 30 : 45);
    if (m_page == Page::Pause) {
        Middle(canvas, letters, 100, 1, m_pausedBy ? "2P PAUSE" : "1P PAUSE", kGold);
        return;
    }
    const std::vector<Row> rows = Rows(port);
    const int count = static_cast<int>(rows.size()), chosen = std::clamp(m_row, 0, std::max(count - 1, 0));
    if (m_page == Page::Main) {
        for (int n = 0; n < count; n++) {
            Middle(canvas, letters, 46 + n * 28, 1, rows[static_cast<size_t>(n)].label, n == chosen ? kChosen : kBlue);
        }
        return;
    }
    Middle(canvas, letters, 14, 1, Title(), kGold);
    Middle(canvas, letters, 208, 0, m_page == Page::PauseMenu ? "PRESS START BUTTON TO CONTINUE" : "PRESS START BUTTON TO EXIT", kText);
    if (m_page == Page::Buttons) {
        const Controls *controls = port.menu.controls;
        const auto value = [&](int column, int row) -> std::string {
            const int action = controls ? ActionOf(*controls, row) : -1;
            if (action < 0) {
                return "---";
            }
            const std::string text = m_padNames ? ShortPad(controls->Pad(column, action)) : Upper(Controls::KeyLabel(controls->Key(column, action)));
            return text == "NO KEY" ? "---" : text;
        };
        const auto across = [&](int column, int y, const std::string &text, int ink) {
            const std::string cut = text.substr(0, 13);
            Text(canvas, letters, (column ? 312 : 72) - Width(0, cut) / 2, y, 0, cut, ink);
        };
        across(0, 42, "1PLAYER", kText);
        across(1, 42, "2PLAYER", kText);
        for (int n = 0; n < count; n++) {
            const int y = 42 + n * 14 + (n ? 4 : 0);
            const bool here = n == chosen;
            if (n == 0) {
                Middle(canvas, letters, y, 0, "< " + rows[0].value + " >", here ? kChosen : kBlue);
                continue;
            }
            const bool isDefault = n == count - 1;
            if (!isDefault) {
                Middle(canvas, letters, y, 0, rows[static_cast<size_t>(n)].label, kText);
            }
            for (int column = 0; column < 2; column++) {
                const bool on = here && column == m_column;
                const bool waits = on && m_listening;
                if (waits && (port.tick / 16) % 2) {
                    continue;
                }
                across(column, y, isDefault ? "DEFAULT" : waits ? "PRESS BUTTON" : value(column, n - 1), on ? kChosen : kBlue);
            }
        }
        return;
    }
    const int step = m_page == Page::PauseMenu ? 22 : 18, top = 50;
    for (int n = 0; n < count; n++) {
        const Row &row = rows[static_cast<size_t>(n)];
        const int y = top + n * step, ink = n == chosen ? kChosen : kBlue;
        if (row.value.empty() && row.stars < 0) {
            Middle(canvas, letters, y, 0, row.label, ink);
            continue;
        }
        Text(canvas, letters, 176 - Width(0, row.label), y, 0, row.label, ink);
        if (row.stars >= 0) {
            for (int star = 0; star < row.of; star++) {
                Star(canvas, 200 + star * 10, y, star < row.stars ? kYellow : kGrey);
            }
        } else {
            Text(canvas, letters, 200, y, 0, row.value, ink);
        }
    }
}

} // namespace port
