// SPDX-License-Identifier: GPL-3.0-only
// Part of cps2recomp (a change to it: a home console's menus round an arcade game).
//
// The console menu ("console_menu"): the arcade game as it would be on a home console. Start in the show puts a coin in,
// so that the board shows its own title with its own voice; Start there opens the main menu over it (Arcade, Versus,
// Training, Colour edit, Option). Start in a fight stops it ("1P PAUSE"); a button then opens the pause menu, Start goes
// on. The letters, colours and sounds are the game's own, read from its ROMs as it runs (runtime/console.h says where).
// The in-game menu (Esc) is as it was.
//
// Not online, nor in a match replay, a movie or made-up play.
#pragma once

#include "../runtime/console.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace port {

struct Port;

void RegisterConsoleFeatures();

class Console {
public:
    // Before each frame the game runs: the players' controls as they are to reach it (the menu's own presses taken out,
    // a coin or a Start put in)
    void Frame(Port &port, uint16_t *pads);
    // Each tick: true while the game is stopped by the pause (its music goes on)
    bool Stopped(Port &port);
    // After the game's frames of a tick: the sound made mono, if it is to be
    void Sound(std::vector<int16_t> &sound) const;
    // Over the picture (red in the low byte), whose own 384 columns are in its middle
    void Draw(const Port &port, uint32_t *pixels, int width, int height) const;
    // The menu asks for a key or button (Button config.): the window's events are its answer
    bool Listening() const {
        return m_listening;
    }
    bool Listen(Port &port, const SDL_Event &event);
    // For the window: full screen asked for (once), and whether it is; a gamepad to shake (a player's hit, ms)
    bool TakeFullScreen() {
        const bool asked = m_fullScreenAsked;
        m_fullScreenAsked = false;
        return asked;
    }
    bool TakeQuit() {
        const bool asked = m_quitAsked;
        m_quitAsked = false;
        return asked;
    }
    bool fullScreen = false;
    int shake[2] = {0, 0};

private:
    enum class Page { None, Main, Option, Screen, Buttons, Pause, PauseMenu };
    enum class Mode { None, Arcade, Versus, Training, Colours };
    enum class Ask { None, Start, ToTitle }; // (what the game is being taken to)
    struct Row {
        std::string label, value;
        int stars = -1, of = 0; // (a value of stars)
        std::function<void(Port &, int by)> change; // (left, right; 0: chosen)
        bool chooses = false;                       // (a button chooses it, left and right do nothing)
    };
    static bool On(const Port &port);
    std::vector<Row> Rows(const Port &port) const;
    void Press(Port &port, unsigned pressed, int player);
    void Go(Page page, int row = 0);
    void Begin(Port &port, Mode mode, int player);
    void Leave(Port &port);
    void Play(Port &port, int sound) const;
    unsigned Edges(const uint16_t *pads, int &player); // (the presses, a direction held repeated)
    const char *Title() const;

    Page m_page = Page::None, m_under = Page::None; // (what Option, Screen and Buttons go back to)
    int m_row = 0, m_underRow = 0, m_column = 0;
    Mode m_mode = Mode::None;
    Ask m_ask = Ask::None;
    int m_askFrames = 0, m_askPlayer = 0, m_coin = 0;
    int m_pausedBy = 0, m_song = 0, m_gone = 0;
    bool m_quitAsked = false;
    bool m_songPlays = false, m_padNames = true;
    bool m_listening = false, m_fullScreenAsked = false;
    bool m_settle = false; // (what is held is nobody's until let go)
    uint16_t m_was = 0, m_wasOf[2] = {0, 0};
    int m_held = 0;
    int m_health[2] = {-1, -1};
    mutable std::vector<uint32_t> m_kept; // (the colour editor's last picture, shown while its viewer starts again)
};

} // namespace port
