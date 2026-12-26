// SPDX-License-Identifier: GPL-3.0-only
// Part of XvSF PC, a change to cps2recomp.
//
// The program opened by itself, as an app with no launcher beside it: where it keeps the player's things, and the ROM
// set asked for the first time. The files the player chooses are copied to rom/ in the program's own folder
// (~/Library/Application Support/X-Men vs Street Fighter PC on macOS, %APPDATA% on Windows; user/ beside the program
// with a portable.txt there), so they can be moved or deleted afterwards. A rom/ folder beside the program does as well.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace port {

struct Options;

constexpr const char *kStandAloneName = "X-Men vs Street Fighter PC";

// Fills in the options of a program started with nothing but, perhaps, the ROM set's files (dropped on it). `check` says
// whether a folder has the set, or why not. False: the player chose to leave.
bool StandAlone(Options &opt, const std::vector<std::string> &given, const std::function<bool(const std::string &, std::string &)> &check);
// The full screen left as the player had it (settings.ini, [window] full_screen); nothing for a run from the command line
void KeepFullScreen(const Options &opt, bool on);

} // namespace port
