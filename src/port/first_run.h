// SPDX-License-Identifier: GPL-3.0-only
// What the window of the first start says (standalone.cpp): the files the game needs, each with its exact version, and
// what is wrong with the ones chosen, in plain words.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace port {

struct NeededFile {
    const char *file; // its name, as emulators have it
    const char *what; // the game and its version
};

inline bool EndsWith(const std::string &text, const std::string &end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}
inline bool IsArchive(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return EndsWith(name, ".zip") || EndsWith(name, ".7z") || EndsWith(name, ".rar");
}

// why: the ROM reader's own words (machine/romset.cpp); place: the folder it read
inline std::string WhatIsWrong(const std::vector<NeededFile> &needed, const std::string &why, const std::filesystem::path &place) {
    std::vector<std::string> archives, absent;
    for (const NeededFile &n : needed) {
        std::error_code e;
        if (IsArchive(n.file)) {
            archives.push_back(n.file);
            const std::filesystem::path base = place / n.file;
            const auto there = [&](const char *end) { return std::filesystem::exists(std::filesystem::path(base).replace_extension(end), e); };
            if (!there(".zip") && !there(".7z") && !there(".rar")) {
                absent.push_back(n.file);
            }
        }
    }
    const auto last = [](const std::string &path) { return path.substr(path.find_last_of("/\\") + 1); }; // (npos + 1: all of it)
    static const std::string kMissing = "missing file: ", kOther = " is not the file this port is made from";
    if (!absent.empty() && (why.empty() || why.rfind(kMissing, 0) == 0) && !EndsWith(why, ".key")) {
        return absent[0] + " is missing.";
    }
    const std::string which = archives.size() == 1 ? "This " + archives[0] + " is" : "One of the zip files is";
    if (why.rfind(kMissing, 0) == 0) {
        const std::string name = last(why);
        return EndsWith(name, ".key") ? "The key is missing: " + name + "." : which + " another version of the game, or not complete: it has no " + name + " inside.";
    }
    if (const size_t at = why.find(kOther); at != std::string::npos) {
        const std::string name = last(why.substr(0, at));
        return EndsWith(name, ".key") ? "This " + name + " is the key of another version." : which + " another version of the game, or was changed (" + name + ").";
    }
    return why;
}

// chosen: the names of the files just chosen (none: the first time)
inline std::string FirstRunText(const std::vector<NeededFile> &needed, const std::string &note, const std::string &wrong, const std::vector<std::string> &chosen) {
    std::string text;
    if (wrong.empty()) {
        text = "This program does not include the game: it needs your own copy.\n\n";
    } else {
        // (only something missing: the ones chosen are kept, so that one alone is enough)
        const auto asked = [&](const std::string &name) {
            return std::any_of(needed.begin(), needed.end(), [&](const NeededFile &n) { return name == n.file; });
        };
        const bool almost = !chosen.empty() && wrong.find("missing") != std::string::npos && std::all_of(chosen.begin(), chosen.end(), asked);
        text = (almost ? "Almost there.\n\n" : "These are not the right files.\n\n") + wrong + (almost ? " You can choose just that one.\n" : "\n");
        if (!chosen.empty()) {
            text += "You chose: ";
            for (size_t i = 0; i < chosen.size() && i < 6; i++) {
                text += (i ? ", " : "") + chosen[i];
            }
            text += chosen.size() > 6 ? "...\n" : "\n";
        }
        text += "\n";
    }
    text += needed.size() == 1 ? "It has to be exactly this file:\n\n" : "They have to be exactly these files:\n\n";
    for (const NeededFile &n : needed) {
        text += std::string("\u2022 ") + n.file + "\n    " + n.what + "\n";
    }
    text += "\n" + note + "\n\n";
    text += needed.size() == 1 ? "Choose it now. It is copied, so this is asked only once." : "Choose them now, all at once. They are copied, so this is asked only once.";
    return text;
}

} // namespace port
