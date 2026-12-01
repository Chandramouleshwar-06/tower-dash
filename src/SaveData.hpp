// SaveData.hpp - persistent progress + settings stored in save.txt (key=value).
// The browser build keeps the same text in localStorage instead.
#pragma once

#include <array>
#include <fstream>
#include <sstream>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

struct SaveData {
    static constexpr int kTowers = 3;

    int unlocked = 1;                 // highest tower the player may select (1..3)
    bool hasDash = false;             // dash core collected
    bool hasWallJump = false;         // wall-jump gloves collected
    std::array<float, kTowers> bestTime{0.f, 0.f, 0.f};  // 0 = never cleared
    std::array<int, kTowers> medal{0, 0, 0};             // 0 none,1 bronze,2 silver,3 gold,4 dev
    std::array<int, kTowers> cogMask{0, 0, 0};           // bit i = cog i found
    bool cleared[kTowers] = {false, false, false};

    // settings
    int musicVolume = 45;
    int sfxVolume = 70;
    bool fullscreen = false;
    bool debugDefault = true;  // F1 hitbox overlay starts enabled (spec)
    bool readOnly = false;     // test runs never touch save.txt

    void load(const std::string& path = "save.txt") {
#ifdef __EMSCRIPTEN__
        (void)path;
        std::istringstream in(emscripten_run_script_string(
            "(function(){try{return localStorage.getItem('towerdash_save')||''}catch(e){return ''}})()"));
#else
        std::ifstream in(path);
        if (!in) return;
#endif
        std::string line;
        while (std::getline(in, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            try {
                if (k == "unlocked") unlocked = std::stoi(v);
                else if (k == "dash") hasDash = std::stoi(v) != 0;
                else if (k == "walljump") hasWallJump = std::stoi(v) != 0;
                else if (k == "music") musicVolume = std::stoi(v);
                else if (k == "sfx") sfxVolume = std::stoi(v);
                else if (k == "fullscreen") fullscreen = std::stoi(v) != 0;
                else if (k == "debug") debugDefault = std::stoi(v) != 0;
                else if (k.size() == 5 && k.rfind("best", 0) == 0) bestTime[idx(k[4])] = std::stof(v);
                else if (k.size() == 6 && k.rfind("medal", 0) == 0) medal[idx(k[5])] = std::stoi(v);
                else if (k.size() == 5 && k.rfind("cogs", 0) == 0) cogMask[idx(k[4])] = std::stoi(v);
                else if (k.size() == 8 && k.rfind("cleared", 0) == 0) cleared[idx(k[7])] = std::stoi(v) != 0;
            } catch (...) {
                // ignore malformed lines
            }
        }
        if (unlocked < 1) unlocked = 1;
        if (unlocked > kTowers) unlocked = kTowers;
    }

    void save(const std::string& path = "save.txt") const {
        if (readOnly) return;
#ifdef __EMSCRIPTEN__
        (void)path;
        std::ostringstream out;
#else
        std::ofstream out(path);
#endif
        out << "unlocked=" << unlocked << "\n"
            << "dash=" << hasDash << "\n"
            << "walljump=" << hasWallJump << "\n"
            << "music=" << musicVolume << "\n"
            << "sfx=" << sfxVolume << "\n"
            << "fullscreen=" << fullscreen << "\n"
            << "debug=" << debugDefault << "\n";
        for (int i = 0; i < kTowers; ++i) {
            out << "best" << (i + 1) << "=" << bestTime[i] << "\n"
                << "medal" << (i + 1) << "=" << medal[i] << "\n"
                << "cogs" << (i + 1) << "=" << cogMask[i] << "\n"
                << "cleared" << (i + 1) << "=" << cleared[i] << "\n";
        }
#ifdef __EMSCRIPTEN__
        EM_ASM({ try { localStorage.setItem('towerdash_save', UTF8ToString($0)); } catch (e) {} }, out.str().c_str());
#endif
    }

private:
    static int idx(char c) {
        int i = c - '1';
        return (i < 0 || i >= kTowers) ? 0 : i;
    }
};
