// main.cpp - Tower Dash entry point.
//
// Usage:  main.exe [options]
//   --level N            start directly in tower N (1..3)
//   --boss N             start in tower N's boss arena
//   --tutorial           start the tutorial level
//   --state S            open a menu screen: menu | select | settings | clear | credits
//   --at COL,ROW         place the player on that tile (testing)
//   --screenshot FILE    run --frames frames with a fixed timestep, save a PNG, quit
//   --frames K           frames to run before the screenshot (default 90)
//   --demo               hold RIGHT during a screenshot run
//   --script "F:KEYS;.." scripted input from frame F (L R U D held, J jump held,
//                        j jump press, x dash press) - for automated tests
//   --nosave             do not write save.txt (implied by --screenshot / --check)
//   --abilities          start with dash + wall-jump (testing, never saved)
//   --debug 0|1          force the F1 hitbox overlay off/on
//   --check              load every asset + level, simulate 2s each, report, quit
#include "Game.hpp"

#include <cstring>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    Game::Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        try {
            if (a == "--level") opt.startTower = std::stoi(next());
            else if (a == "--boss") {
                opt.startTower = std::stoi(next());
                opt.startBoss = true;
            } else if (a == "--state") opt.startState = next();
            else if (a == "--screenshot") opt.screenshot = next();
            else if (a == "--frames") opt.frames = std::stoi(next());
            else if (a == "--debug") opt.debug = std::stoi(next());
            else if (a == "--demo") opt.demoInput = true;
            else if (a == "--script") opt.script = next();
            else if (a == "--nosave") opt.noSave = true;
            else if (a == "--abilities") opt.grantAbilities = true;
            else if (a == "--tutorial") opt.startTutorial = true;
            else if (a == "--check") opt.checkOnly = true;
            else if (a == "--at") {
                std::string v = next();
                auto comma = v.find(',');
                if (comma != std::string::npos) {
                    opt.atCol = std::stoi(v.substr(0, comma));
                    opt.atRow = std::stoi(v.substr(comma + 1));
                }
            } else if (a == "--help" || a == "-h") {
                std::cout << "Tower Dash options: --level N | --boss N | --state S | --at C,R | --screenshot F "
                             "[--frames K] [--demo] | --debug 0/1 | --check\n";
                return 0;
            }
        } catch (...) {
            std::cerr << "bad value for " << a << "\n";
            return 2;
        }
    }

#ifdef __EMSCRIPTEN__
    // the browser main loop outlives main(), so the game must not live on its stack
    static Game* game = new Game(opt);
    return game->run();
#else
    Game game(opt);
    return game.run();
#endif
}
