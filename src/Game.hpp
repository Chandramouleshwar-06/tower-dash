// Game.hpp - owns the window, the state machine (menus / play / pause / results),
// level setup, camera, HUD and the main loop.
#pragma once

#include "Assets.hpp"
#include "Audio.hpp"
#include "Boss.hpp"
#include "Enemy.hpp"
#include "Level.hpp"
#include "Particles.hpp"
#include "Player.hpp"
#include "SaveData.hpp"
#include "UI.hpp"
#include "World.hpp"

#include <SFML/Graphics.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Game {
public:
    // Command-line options (see main.cpp).
    struct Options {
        int startTower = 0;        // 1..3 jumps straight into a tower
        bool startBoss = false;    // start in that tower's boss arena
        std::string startState;    // menu | select | settings | clear | credits
        std::string screenshot;    // save a PNG after `frames` frames, then quit
        int frames = 90;
        int atCol = -1, atRow = -1;  // place the player on a tile (testing)
        int debug = -1;            // -1 use setting, 0 off, 1 on
        bool checkOnly = false;    // load everything, report, quit
        bool demoInput = false;    // hold Right during screenshot runs
        std::string script;        // scripted input for automated tests (see main.cpp)
        bool noSave = false;       // never write save.txt (tests)
        bool grantAbilities = false;  // dash + wall-jump unlocked in memory (tests)
        bool startTutorial = false;   // jump straight into the tutorial
    };

    explicit Game(Options opt);
    int run();
    bool frame();  // one main-loop iteration; false when the game should exit

private:
    enum class State { MainMenu, LevelSelect, Settings, Playing, Paused, BossIntro, TowerClear, Credits };

    struct Item {
        char type;  // o cog, r/b/y key, A dash core, G gloves
        sf::Vector2f pos;
        int id = 0;
        bool taken = false;
    };
    struct Checkpoint {
        sf::Vector2f pos;
        bool active = false;
    };

    // setup
    void createWindow();
    void applyViewport();
    bool loadLevel(const std::string& stem);
    void startTower(int n);
    void startTutorial();
    void restartRun();
    void finishTower();
    int checkAllContent();

    // per frame
    void handleEvent(const sf::Event& ev);
    void onKey(sf::Keyboard::Key key);
    void onClick(sf::Vector2f uiPos);
    void update(float dt);
    void updatePlaying(float dt);
    void updateCamera(float dt, bool snap = false);
    void checkPickups();
    void checkHazards();
    void respawn();
    bool exitOpen() const;

    // menus
    std::vector<ui::Button> currentButtons() const;
    void activateButton(int index);
    void setState(State s);

    // drawing
    void render();
    void drawParallax();
    void drawWorld();
    void drawDebug();
    void drawHUD();
    void drawMainMenu();
    void drawLevelSelect();
    void drawSettings();
    void drawPause();
    void drawTowerClear();
    void drawCredits();
    void drawMenuButtons();
    void dimScreen(std::uint8_t alpha);

    int medalFor(float t) const;
    std::string towerName(int n) const;

    Options opt_;
    Assets assets_;
    SaveData save_;
    sf::RenderWindow window_;
    sf::Clock clock_;
    sf::View camera_, uiView_;
    std::unique_ptr<Audio> audio_;
    Particles fx_;
    World world_;
    Level level_;
    std::unique_ptr<Player> player_;
    std::vector<std::unique_ptr<Enemy>> enemies_;
    std::unique_ptr<Boss> boss_;
    std::vector<Item> items_;
    std::vector<Checkpoint> checkpoints_;
    std::vector<sf::Vector2f> levers_;
    struct Hint {
        sf::FloatRect zone;
        std::vector<std::string> lines;
    };
    std::vector<Hint> hints_;
    const Hint* activeHint_ = nullptr;
    bool inTutorial_ = false;
    sf::FloatRect exitRect_;
    sf::Vector2f respawnPos_;
    sf::Vector2f camPos_;

    State state_ = State::MainMenu;
    int menuIndex_ = 0;
    sf::Vector2f mouseUi_{-1.f, -1.f};
    bool debugMode_ = true;
    bool contentOk_ = true;

    // run (one attempt at a tower, including its boss)
    int tower_ = 1;
    float runTime_ = 0.f;
    int deaths_ = 0;
    int cogsRun_ = 0;
    float towerMedals_[4] = {0, 0, 0, 0};
    float introTimer_ = 0.f, nameTimer_ = 0.f;
    std::string message_;
    float messageTimer_ = 0.f;

    // results of the last cleared tower
    float lastTime_ = 0.f;
    int lastMedal_ = 0, lastDeaths_ = 0, lastCogs_ = 0;
    bool lastBest_ = false;

    // rising flood (tower 3 steam, drill chase)
    bool floodActive_ = false;
    float floodY_ = 0.f, floodDelay_ = 0.f;

    // input edges collected from events this frame
    bool jumpPressed_ = false, dashPressed_ = false;

    std::vector<std::pair<int, std::string>> script_;
    int playFrame_ = 0;

    float fps_ = 60.f;
    int frameCount_ = 0;
    float menuTime_ = 0.f;
    float creditsScroll_ = 0.f;
};
