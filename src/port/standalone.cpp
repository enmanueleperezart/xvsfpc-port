// SPDX-License-Identifier: GPL-3.0-only
// Part of XvSF PC, a change to cps2recomp. See standalone.h.

#include "standalone.h"
#include "first_run.h"

#include "port.h"

#include "../recomp-common/folders.h"
#include "../recomp-common/settings.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <memory>

namespace port {

namespace {
    namespace fs = std::filesystem;
    constexpr const char *kTitle = "X-Men vs. Street Fighter";
    // What the player has to choose, with the versions this program is made for
    const std::vector<NeededFile> kNeeded = {
        {"xmvsf.zip", "X-Men vs. Street Fighter, Europe 961004"},
        {"xmvsf.key", "the key of that same version"},
    };
    constexpr const char *kNote = "The number is the date of the version. One with another date does not work.";

    fs::path PathOf(const std::string &text) {
        return fs::path(std::u8string(text.begin(), text.end()));
    }
    std::string TextOf(const fs::path &path) {
        const std::u8string text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    }

    // The name a chosen file is kept by: a browser's second download, "xmvsf (1).zip", is xmvsf.zip
    std::string KeptName(const fs::path &file) {
        std::string stem = TextOf(file.stem()), end = TextOf(file.extension());
        if (stem.size() > 4 && stem.back() == ')') {
            const size_t open = stem.rfind(" (");
            if (open != std::string::npos && std::all_of(stem.begin() + static_cast<long>(open) + 2, stem.end() - 1,
                                                          [](unsigned char c) { return std::isdigit(c); })) {
                stem.resize(open);
            }
        }
        std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return stem + end;
    }
    // (added: the files that were not there before)
    bool Keep(const std::vector<std::string> &files, const fs::path &folder, std::string &error, std::vector<fs::path> &added) {
        std::error_code e;
        fs::create_directories(folder, e);
        for (const std::string &file : files) {
            const fs::path from = PathOf(file), to = folder / PathOf(KeptName(from));
            if (fs::is_directory(from, e)) {
                std::vector<std::string> inside;
                for (const auto &entry : fs::directory_iterator(from, e)) {
                    if (entry.is_regular_file()) {
                        inside.push_back(TextOf(entry.path()));
                    }
                }
                if (!Keep(inside, folder, error, added)) {
                    return false;
                }
                continue;
            }
            if (fs::equivalent(from, to, e)) {
                continue;
            }
            e.clear();
            const bool fresh = !fs::exists(to, e);
            e.clear();
            fs::copy_file(from, to, fs::copy_options::overwrite_existing, e);
            if (e) {
                error = "Could not copy " + TextOf(from.filename()) + ": " + e.message();
                return false;
            }
            if (fresh) {
                added.push_back(to);
            }
        }
        return true;
    }

    // The system's window to choose files, waited for (kept alive past this function should the system answer late)
    struct Answer {
        std::atomic<bool> done{false};
        std::vector<std::string> files;
        std::string error;
    };
    std::vector<std::string> Choose(std::string &error) {
        static const SDL_DialogFileFilter kFilters[] = {{"ROM set and key (zip, 7z, rar, key)", "zip;7z;rar;key"}, {"All files", "*"}};
        auto answer = std::make_shared<Answer>();
        SDL_ShowOpenFileDialog(
            [](void *user, const char *const *files, int) {
                const std::unique_ptr<std::shared_ptr<Answer>> held(static_cast<std::shared_ptr<Answer> *>(user));
                Answer &a = **held;
                if (!files) {
                    a.error = SDL_GetError();
                }
                for (; files && *files; files++) {
                    a.files.push_back(*files);
                }
                a.done = true;
            },
            new std::shared_ptr<Answer>(answer), nullptr, kFilters, static_cast<int>(std::size(kFilters)), nullptr, true);
        while (!answer->done) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
            }
            SDL_Delay(10);
        }
        error = answer->error;
        return answer->files;
    }
    bool Ask(const std::string &text) {
        const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"},
                                                    {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose files"}};
        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, nullptr, kTitle, text.c_str(), 2, buttons, nullptr};
        int pressed = 0;
        return SDL_ShowMessageBox(&box, &pressed) && pressed == 1;
    }
} // namespace

bool StandAlone(Options &opt, const std::vector<std::string> &given, const std::function<bool(const std::string &, std::string &)> &check) {
    const char *base = SDL_GetBasePath();
    const fs::path program = base ? PathOf(base) : fs::path(".");
    fs::path folder = recomp::PortableFolder(program);
    if (!folder.empty()) {
        folder /= kStandAloneName;
    } else if (char *pref = SDL_GetPrefPath("", kStandAloneName)) {
        folder = recomp::NoEndSlash(PathOf(pref));
        SDL_free(pref);
    } else {
        folder = "user";
    }
    std::error_code e;
    fs::create_directories(folder / "saves", e);
    opt.settingsPath = TextOf(folder / "settings.ini");
    opt.eepromPath = TextOf(folder / "saves" / "eeprom.bin");
    {
        recomp::Ini settings(folder / "settings.ini");
        settings.load();
        opt.fullscreen = settings.get("window", "full_screen") == "1";
        if (settings.get("features", "preset").empty()) { // (the first time: with the console menus and the see-through shadows)
            settings.set("features", "preset", "enhanced");
            settings.save();
        }
    }

    std::string error;
    std::vector<fs::path> added;
    std::vector<std::string> chosen;
    const auto names = [&](const std::vector<std::string> &files) {
        chosen.clear();
        for (const std::string &file : files) {
            chosen.push_back(TextOf(PathOf(file).filename()));
        }
    };
    names(given);
    if (!given.empty() && !Keep(given, folder / "rom", error, added)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, error.c_str(), nullptr);
    }
    const fs::path places[] = {folder / "rom", recomp::InstallFolder(program) / "rom", program / "rom"};
    const auto find = [&](std::string &why) {
        for (const fs::path &place : places) {
            std::string one;
            if (fs::is_directory(place, e)) {
                if (check(TextOf(place), one)) {
                    opt.romPath = TextOf(place);
                    return true;
                }
                // (an empty folder has nothing to say)
                if (why.empty() && fs::directory_iterator(place, e) != fs::directory_iterator()) {
                    why = one;
                }
            }
        }
        return false;
    };
    std::string why;
    while (!find(why)) {
        const std::string wrong = why.empty() && chosen.empty() ? "" : WhatIsWrong(kNeeded, why, folder / "rom");
        const std::string text = FirstRunText(kNeeded, kNote, wrong, chosen);
        fprintf(stderr, "%s: no ROM set yet%s%s\n%s\n", kTitle, why.empty() ? "" : ": ", why.c_str(), text.c_str());
        // (another game's zip, just copied, is of no use there; one that was there before is the player's)
        for (const fs::path &file : added) {
            const std::string name = TextOf(file.filename());
            if (IsArchive(name) && std::none_of(kNeeded.begin(), kNeeded.end(), [&](const NeededFile &n) { return PathOf(n.file).stem() == file.stem(); })) {
                fs::remove(file, e);
            }
        }
        added.clear();
        if (!SDL_WasInit(SDL_INIT_VIDEO) && !SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "%s\n", SDL_GetError());
            return false;
        }
        if (!Ask(text)) {
            return false;
        }
        why.clear();
        const std::vector<std::string> files = Choose(why);
        names(files);
        if (!why.empty() || (!files.empty() && !Keep(files, folder / "rom", why, added))) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, why.c_str(), nullptr);
            why.clear();
        }
    }
    opt.standAlone = true;
    return true;
}

void KeepFullScreen(const Options &opt, bool on) {
    if (!opt.standAlone || opt.settingsPath.empty()) {
        return;
    }
    recomp::Ini settings(opt.settingsPath);
    settings.load();
    settings.set("window", "full_screen", on ? "1" : "0");
    settings.save();
}

} // namespace port
