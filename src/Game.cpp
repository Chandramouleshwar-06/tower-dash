// Game.cpp - main loop, state machine, level setup, camera, HUD and menus.
#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace {
constexpr float kViewW = 1280.f;
constexpr float kViewH = 720.f;
const sf::Color kCyan(90, 230, 214);
const sf::Color kGold(255, 214, 90);
const sf::Color kRed(255, 90, 80);
}  // namespace

// =========================================================================== //
// Setup
// =========================================================================== //
Game::Game(Options opt) : opt_(std::move(opt)) {
    // parse "--script 0:R;30:Rj;..." into (frame, keys) pairs
    std::string s = opt_.script;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t end = s.find(';', pos);
        std::string item = s.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        size_t colon = item.find(':');
        if (colon != std::string::npos) {
            try {
                script_.push_back({std::stoi(item.substr(0, colon)), item.substr(colon + 1)});
            } catch (...) {
            }
        }
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    contentOk_ = assets_.loadAll();
    save_.load();
    save_.readOnly = opt_.noSave || !opt_.screenshot.empty() || opt_.checkOnly;
    if (opt_.grantAbilities) save_.hasDash = save_.hasWallJump = true;
    debugMode_ = opt_.debug >= 0 ? opt_.debug == 1 : save_.debugDefault;
    audio_ = std::make_unique<Audio>(assets_);
    audio_->sfxVolume = static_cast<float>(save_.sfxVolume);
    audio_->setMusicVolume(static_cast<float>(save_.musicVolume));
    if (!opt_.screenshot.empty() || opt_.checkOnly) {  // silent test runs
        audio_->sfxVolume = 0.f;
        audio_->setMusicVolume(0.f);
    }

    world_.level = &level_;
    world_.fx = &fx_;
    world_.audio = audio_.get();
    world_.assets = &assets_;
    if (contentOk_) {
        player_ = std::make_unique<Player>(assets_, world_);
        world_.player = player_.get();
        player_->hasDash = save_.hasDash;
        player_->hasWallJump = save_.hasWallJump;
    }
    camera_.setSize({kViewW, kViewH});
    uiView_.setSize({kViewW, kViewH});
    uiView_.setCenter({kViewW / 2.f, kViewH / 2.f});
}

void Game::createWindow() {
    if (save_.fullscreen) {
        window_.create(sf::VideoMode::getDesktopMode(), "Tower Dash", sf::State::Fullscreen);
    } else {
        window_.create(sf::VideoMode({1280, 720}), "Tower Dash", sf::Style::Titlebar | sf::Style::Close);
    }
    window_.setVerticalSyncEnabled(false);
    window_.setFramerateLimit(60);
    window_.setKeyRepeatEnabled(false);
    applyViewport();
}

// Letterbox the fixed 1280x720 logical view into whatever the window size is.
void Game::applyViewport() {
    sf::Vector2u ws = window_.getSize();
    if (ws.x == 0 || ws.y == 0) return;
    float winRatio = static_cast<float>(ws.x) / ws.y, viewRatio = kViewW / kViewH;
    sf::FloatRect vp({0.f, 0.f}, {1.f, 1.f});
    if (winRatio > viewRatio) {
        vp.size.x = viewRatio / winRatio;
        vp.position.x = (1.f - vp.size.x) / 2.f;
    } else if (winRatio < viewRatio) {
        vp.size.y = winRatio / viewRatio;
        vp.position.y = (1.f - vp.size.y) / 2.f;
    }
    camera_.setViewport(vp);
    uiView_.setViewport(vp);
}

std::string Game::towerName(int n) const {
    static const char* names[] = {"THE FACTORY", "THE FOUNDRY", "THE SERVER FARM"};
    return (n >= 1 && n <= 3) ? names[n - 1] : "?";
}

int Game::medalFor(float t) const {
    if (towerMedals_[0] <= 0.f) return 0;
    if (t <= towerMedals_[3]) return 4;
    if (t <= towerMedals_[0]) return 3;
    if (t <= towerMedals_[1]) return 2;
    if (t <= towerMedals_[2]) return 1;
    return 0;
}

// Load a level file and build every entity from it.
bool Game::loadLevel(const std::string& stem) {
    std::string err;
    if (!level_.load("levels/" + stem + ".txt", err)) {
        std::cerr << "[level] " << err << "\n";
        return false;
    }
    world_.time = 0.f;
    world_.shake = 0.f;
    for (bool& k : world_.keys) k = false;
    fx_.clear();
    enemies_.clear();
    boss_.reset();
    items_.clear();
    checkpoints_.clear();
    levers_.clear();
    hints_.clear();
    activeHint_ = nullptr;
    const bool tutorial = level_.kind == "tutorial";
    if (level_.kind == "tower")
        for (int i = 0; i < 4; ++i) towerMedals_[i] = level_.medals[i];

    sf::Vector2f spawn{100.f, level_.heightPx() - 64.f};
    sf::Vector2f bossAnchor{0.f, 0.f};
    int cogId = 0;
    for (const auto& e : level_.entities) {
        switch (e.ch) {
            case '^': enemies_.push_back(std::make_unique<Spikes>(assets_, world_, e)); break;
            case 'B': enemies_.push_back(std::make_unique<PatrolBot>(assets_, world_, e)); break;
            case 'D': enemies_.push_back(std::make_unique<Drone>(assets_, world_, e)); break;
            case 'T': enemies_.push_back(std::make_unique<Turret>(assets_, world_, e)); break;
            case 'V': enemies_.push_back(std::make_unique<SteamVent>(assets_, world_, e)); break;
            case 'C': enemies_.push_back(std::make_unique<Crusher>(assets_, world_, e)); break;
            case 'F': enemies_.push_back(std::make_unique<ElectricFence>(assets_, world_, e)); break;
            case 'S': spawn = e.groundPos(); break;
            case 'P': checkpoints_.push_back({e.groundPos(), false}); break;
            case 'E':
                exitRect_ = {{e.col * TILE, (e.row + 1) * TILE - 96.f}, {64.f, 96.f}};
                break;
            case 'o': items_.push_back({'o', e.groundPos(), cogId++, false}); break;
            case 'r':
            case 'b':
            case 'y': items_.push_back({e.ch, e.groundPos(), 0, false}); break;
            case 'A':
                if (!save_.hasDash || tutorial) items_.push_back({'A', e.groundPos(), 0, false});
                break;
            case 'G':
                if (!save_.hasWallJump || tutorial) items_.push_back({'G', e.groundPos(), 0, false});
                break;
            case 'I': {
                // hint zone: w tiles wide starting at its column, covering that floor
                Hint h;
                float w = e.num("w", 6.f) * TILE;
                h.zone = {{e.col * TILE, (e.row - 5) * TILE}, {w, 6.f * TILE}};
                std::string text = e.str("text", "");
                for (char& ch : text)
                    if (ch == '_') ch = ' ';
                size_t start = 0;
                while (true) {
                    size_t bar = text.find('|', start);
                    h.lines.push_back(text.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
                    if (bar == std::string::npos) break;
                    start = bar + 1;
                }
                hints_.push_back(h);
                break;
            }
            case 'Q': levers_.push_back(e.groundPos()); break;
            case 'K': bossAnchor = {(e.col + 0.5f) * TILE, (e.row + 1) * TILE}; break;
            default: break;
        }
    }
    // cogs already found in an earlier run stay collected-looking but still count
    for (auto& it : items_)
        if (it.type == 'o' && (cogsRun_ & (1 << it.id))) it.taken = true;

    floodActive_ = level_.hasFlood;
    floodY_ = level_.heightPx() + 64.f;
    floodDelay_ = level_.floodDelay;

    if (level_.kind == "golem") {
        std::vector<SteamVent*> vents;
        for (auto& en : enemies_)
            if (auto* v = dynamic_cast<SteamVent*>(en.get()); v && v->isBossVent()) vents.push_back(v);
        boss_ = std::make_unique<SteamGolem>(world_, assets_, bossAnchor, vents);
    } else if (level_.kind == "furnace") {
        sf::Vector2f top{bossAnchor.x + TILE / 2.f, bossAnchor.y - 4.f * TILE};
        boss_ = std::make_unique<FurnaceGuardian>(world_, assets_, top, (level_.H - 1) * TILE, levers_);
    } else if (level_.kind == "drill") {
        boss_ = std::make_unique<DrillChase>(world_, assets_, &floodY_);
    }

    if (opt_.atCol >= 0 && opt_.atRow >= 0) {
        spawn = {(opt_.atCol + 0.5f) * TILE, (opt_.atRow + 1) * TILE};
        opt_.atCol = opt_.atRow = -1;  // only once
    }
    respawnPos_ = spawn;
    // the tutorial hands out its own (temporary) abilities via pickups
    player_->hasDash = tutorial ? false : save_.hasDash;
    player_->hasWallJump = tutorial ? false : save_.hasWallJump;
    player_->spawnAt(spawn);
    updateCamera(0.f, true);
    audio_->playMusic(level_.music);
    nameTimer_ = 3.5f;
    if (boss_) {
        introTimer_ = 2.2f;
        setState(State::BossIntro);
    } else {
        setState(State::Playing);
    }
    return true;
}

void Game::startTutorial() {
    inTutorial_ = true;
    runTime_ = 0.f;
    deaths_ = 0;
    cogsRun_ = 0;
    message_.clear();
    loadLevel("tutorial");
}

void Game::restartRun() {
    if (inTutorial_) startTutorial();
    else startTower(tower_);
}

void Game::startTower(int n) {
    inTutorial_ = false;
    tower_ = std::clamp(n, 1, 3);
    runTime_ = 0.f;
    deaths_ = 0;
    cogsRun_ = 0;
    message_.clear();
    loadLevel("tower" + std::to_string(tower_));
}

// Boss beaten and exit reached: record results, unlock the next tower.
void Game::finishTower() {
    int i = tower_ - 1;
    lastTime_ = runTime_;
    lastDeaths_ = deaths_;
    lastCogs_ = 0;
    for (int b = 0; b < 3; ++b) lastCogs_ += (cogsRun_ >> b) & 1;
    lastMedal_ = medalFor(runTime_);
    lastBest_ = save_.bestTime[i] <= 0.f || runTime_ < save_.bestTime[i];
    if (lastBest_) save_.bestTime[i] = runTime_;
    save_.medal[i] = std::max(save_.medal[i], lastMedal_);
    save_.cogMask[i] |= cogsRun_;
    save_.cleared[i] = true;
    save_.unlocked = std::max(save_.unlocked, std::min(3, tower_ + 1));
    save_.save();
    audio_->playMusic("");
    audio_->play("win");
    setState(State::TowerClear);
}

// --check: make sure every asset and level loads and builds.
int Game::checkAllContent() {
    if (!contentOk_) {
        std::cerr << "CHECK FAILED: missing assets (see above)\n";
        return 1;
    }
    const char* stems[] = {"tower1", "tower1_boss", "tower2", "tower2_boss", "tower3", "tower3_boss", "tutorial"};
    int fails = 0;
    for (const char* s : stems) {
        if (!loadLevel(s)) {
            ++fails;
            continue;
        }
        for (int k = 0; k < 120; ++k) updatePlaying(1.f / 60.f);  // simulate 2 seconds
        std::cout << "  level " << s << ": " << level_.W << "x" << level_.H << " tiles, " << enemies_.size()
                  << " hazards, " << level_.ladders.size() << " ladders, " << checkpoints_.size() << " checkpoints"
                  << (boss_ ? ", boss: " + boss_->title() : std::string()) << "\n";
    }
    std::cout << (fails ? "CHECK FAILED\n" : "CHECK OK: all assets and levels load\n");
    return fails ? 1 : 0;
}

// =========================================================================== //
// Main loop
// =========================================================================== //
int Game::run() {
    if (opt_.checkOnly) return checkAllContent();
    if (!contentOk_) {
        std::cerr << "Tower Dash could not load its assets. Run generate_assets.py / generate_sounds.py.\n";
        return 1;
    }
    createWindow();

    if (opt_.startTutorial) {
        startTutorial();
    } else if (opt_.startTower > 0) {
        tower_ = std::clamp(opt_.startTower, 1, 3);
        if (opt_.startBoss) {
            runTime_ = 0.f;
            deaths_ = cogsRun_ = 0;
            std::string boss = "tower" + std::to_string(tower_);
            // the tower file holds the medal targets
            Level tmp;
            std::string err;
            if (tmp.load("levels/" + boss + ".txt", err))
                for (int i = 0; i < 4; ++i) towerMedals_[i] = tmp.medals[i];
            loadLevel(boss + "_boss");
        } else {
            startTower(tower_);
        }
    } else {
        audio_->playMusic("factory");
        if (opt_.startState == "select") setState(State::LevelSelect);
        else if (opt_.startState == "settings") setState(State::Settings);
        else if (opt_.startState == "credits") setState(State::Credits);
        else if (opt_.startState == "clear") {
            lastTime_ = 151.37f;
            lastDeaths_ = 7;
            lastCogs_ = 2;
            lastMedal_ = 3;
            lastBest_ = true;
            setState(State::TowerClear);
        } else setState(State::MainMenu);
    }

    clock_.restart();
#ifdef __EMSCRIPTEN__
    // the browser drives the loop (one frame per requestAnimationFrame)
    emscripten_set_main_loop_arg([](void* g) { static_cast<Game*>(g)->frame(); }, this, 0, true);
    return 0;
#else
    while (frame()) {
    }
    save_.save();
    return 0;
#endif
}

// One iteration of the main loop. Returns false once the game should exit.
bool Game::frame() {
    if (!window_.isOpen()) return false;
    const bool fixedStep = !opt_.screenshot.empty();
    float dt = clock_.restart().asSeconds();
    if (fixedStep) dt = 1.f / 60.f;
    dt = std::min(dt, 1.f / 30.f);  // avoid huge steps after a stall
    fps_ += ((dt > 0.f ? 1.f / dt : 60.f) - fps_) * 0.05f;

    jumpPressed_ = dashPressed_ = false;
    while (const std::optional event = window_.pollEvent()) handleEvent(*event);
    if (!window_.isOpen()) return false;

    update(dt);
    render();
    ++frameCount_;
    if (fixedStep && frameCount_ >= opt_.frames) {
        sf::Texture shot;
        if (shot.resize(window_.getSize())) {
            shot.update(window_);
            if (shot.copyToImage().saveToFile(opt_.screenshot))
                std::cout << "screenshot saved: " << opt_.screenshot << "\n";
        }
        if (player_ && (state_ == State::Playing || state_ == State::BossIntro)) {
            sf::Vector2f pf = player_->feet();
            std::cout << "player feet=(" << pf.x << "," << pf.y << ") state=" << player_->stateName()
                      << " deaths=" << deaths_ << " level=" << level_.stem
                      << " dash=" << player_->hasDash << " walljump=" << player_->hasWallJump;
            if (boss_)
                std::cout << " bossHP=" << boss_->hp() << "/" << boss_->maxHp()
                          << " bossDefeated=" << boss_->defeated();
            std::cout << "\n";
        }
        window_.close();
        return false;
    }
    window_.display();
    return true;
}

void Game::handleEvent(const sf::Event& ev) {
    if (ev.is<sf::Event::Closed>()) {
        window_.close();
    } else if (const auto* kp = ev.getIf<sf::Event::KeyPressed>()) {
        onKey(kp->code);
    } else if (const auto* mb = ev.getIf<sf::Event::MouseButtonPressed>()) {
        if (mb->button == sf::Mouse::Button::Left) onClick(window_.mapPixelToCoords(mb->position, uiView_));
    } else if (const auto* mm = ev.getIf<sf::Event::MouseMoved>()) {
        sf::Vector2f p = window_.mapPixelToCoords(mm->position, uiView_);
        if (p != mouseUi_) {
            mouseUi_ = p;
            auto buttons = currentButtons();
            for (size_t i = 0; i < buttons.size(); ++i)
                if (buttons[i].enabled && buttons[i].contains(p) && menuIndex_ != static_cast<int>(i)) {
                    menuIndex_ = static_cast<int>(i);
                    audio_->play("select", 0.5f);
                }
        }
    } else if (ev.is<sf::Event::Resized>()) {
        applyViewport();
    } else if (ev.is<sf::Event::FocusLost>()) {
        if (state_ == State::Playing && opt_.screenshot.empty()) setState(State::Paused);
    }
}

void Game::onKey(sf::Keyboard::Key key) {
    using K = sf::Keyboard::Key;
    if (key == K::F1) {
        debugMode_ = !debugMode_;
        return;
    }
    if (state_ == State::Playing || state_ == State::BossIntro) {
        if (key == K::Space) jumpPressed_ = true;
        if (key == K::X || key == K::LShift || key == K::RShift) dashPressed_ = true;
        if (key == K::Escape || key == K::P) setState(State::Paused);
        if (key == K::R) restartRun();
        return;
    }
    if (state_ == State::Credits) {
        if (key == K::Enter || key == K::Escape || key == K::Space) setState(State::MainMenu);
        return;
    }
    auto buttons = currentButtons();
    int n = static_cast<int>(buttons.size());
    if (n == 0) return;
    auto moveSel = [&](int d) {
        for (int k = 0; k < n; ++k) {
            menuIndex_ = (menuIndex_ + d + n) % n;
            if (buttons[menuIndex_].enabled) break;
        }
        audio_->play("select", 0.5f);
    };
    bool horizontalMenu = state_ == State::LevelSelect;
    if (key == K::Down || (horizontalMenu && key == K::Right)) moveSel(1);
    else if (key == K::Up || (horizontalMenu && key == K::Left)) moveSel(-1);
    else if (key == K::Enter || key == K::Space) activateButton(menuIndex_);
    else if (key == K::Escape) {
        if (state_ == State::Paused) setState(State::Playing);
        else if (state_ == State::LevelSelect || state_ == State::Settings) setState(State::MainMenu);
    } else if (state_ == State::Settings && (key == K::Left || key == K::Right)) {
        int d = key == K::Right ? 1 : -1;
        if (menuIndex_ == 0) save_.musicVolume = std::clamp(save_.musicVolume + d * 10, 0, 100);
        if (menuIndex_ == 1) save_.sfxVolume = std::clamp(save_.sfxVolume + d * 10, 0, 100);
        audio_->setMusicVolume(static_cast<float>(save_.musicVolume));
        audio_->sfxVolume = static_cast<float>(save_.sfxVolume);
        audio_->play("select");
        save_.save();
    }
}

void Game::onClick(sf::Vector2f p) {
    if (state_ == State::Playing) {
        sf::FloatRect menuBtn({kViewW - 132.f, 12.f}, {120.f, 40.f});
        if (menuBtn.contains(p)) setState(State::Paused);
        return;
    }
    if (state_ == State::Credits) {
        setState(State::MainMenu);
        return;
    }
    auto buttons = currentButtons();
    for (size_t i = 0; i < buttons.size(); ++i)
        if (buttons[i].enabled && buttons[i].contains(p)) {
            menuIndex_ = static_cast<int>(i);
            activateButton(static_cast<int>(i));
            return;
        }
}

void Game::setState(State s) {
    state_ = s;
    menuIndex_ = 0;
    if (s == State::MainMenu || s == State::LevelSelect || s == State::Settings || s == State::Credits) {
        audio_->playMusic("factory");
        creditsScroll_ = 0.f;
    }
    if (s == State::LevelSelect) menuIndex_ = std::max(0, save_.unlocked - 1);
}

// =========================================================================== //
// Menus
// =========================================================================== //
std::vector<ui::Button> Game::currentButtons() const {
    std::vector<ui::Button> b;
    auto centred = [&](float y, const std::string& label, float w = 300.f) {
        return ui::Button{{{kViewW / 2.f - w / 2.f, y}, {w, 46.f}}, label, true};
    };
    switch (state_) {
        case State::MainMenu:
            b.push_back(centred(376.f, "PLAY"));
            b.push_back(centred(430.f, "TUTORIAL"));
            b.push_back(centred(484.f, "SETTINGS"));
            b.push_back(centred(538.f, "CREDITS"));
#ifndef __EMSCRIPTEN__  // a browser tab has nothing to quit to
            b.push_back(centred(592.f, "QUIT"));
#endif
            break;
        case State::LevelSelect:
            for (int i = 0; i < 3; ++i)
                b.push_back({{{70.f + i * 390.f, 150.f}, {360.f, 400.f}}, towerName(i + 1), i + 1 <= save_.unlocked});
            b.push_back(centred(600.f, "BACK"));
            break;
        case State::Settings: {
            b.push_back(centred(200.f, "MUSIC  < " + std::to_string(save_.musicVolume) + " >", 520.f));
            b.push_back(centred(260.f, "SFX    < " + std::to_string(save_.sfxVolume) + " >", 520.f));
            b.push_back(centred(320.f, std::string("FULLSCREEN: ") + (save_.fullscreen ? "ON" : "OFF"), 520.f));
            b.push_back(centred(380.f, std::string("DEBUG HITBOXES AT START: ") + (save_.debugDefault ? "ON" : "OFF"), 520.f));
            b.push_back(centred(440.f, "RESET PROGRESS", 520.f));
            b.push_back(centred(520.f, "BACK"));
            break;
        }
        case State::Paused:
            b.push_back(centred(250.f, "RESUME"));
            b.push_back(centred(310.f, inTutorial_ ? "RESTART TUTORIAL" : "RESTART TOWER"));
            b.push_back(centred(370.f, "LEVEL SELECT"));
            b.push_back(centred(430.f, "MAIN MENU"));
#ifndef __EMSCRIPTEN__
            b.push_back(centred(490.f, "QUIT GAME"));
#endif
            break;
        case State::TowerClear:
            b.push_back(centred(540.f, tower_ < 3 ? "NEXT TOWER" : "CREDITS"));
            b.push_back(centred(600.f, "LEVEL SELECT"));
            break;
        default: break;
    }
    return b;
}

void Game::activateButton(int i) {
    audio_->play("select");
    switch (state_) {
        case State::MainMenu:
            if (i == 0) setState(State::LevelSelect);
            else if (i == 1) startTutorial();
            else if (i == 2) setState(State::Settings);
            else if (i == 3) setState(State::Credits);
            else window_.close();
            break;
        case State::LevelSelect:
            if (i < 3) {
                if (i + 1 <= save_.unlocked) startTower(i + 1);
            } else {
                setState(State::MainMenu);
            }
            break;
        case State::Settings:
            if (i == 2) {
                save_.fullscreen = !save_.fullscreen;
                save_.save();
                createWindow();
                menuIndex_ = 2;
            } else if (i == 3) {
                save_.debugDefault = !save_.debugDefault;
                debugMode_ = save_.debugDefault;
                save_.save();
            } else if (i == 4) {
                SaveData fresh;
                fresh.musicVolume = save_.musicVolume;
                fresh.sfxVolume = save_.sfxVolume;
                fresh.fullscreen = save_.fullscreen;
                fresh.debugDefault = save_.debugDefault;
                save_ = fresh;
                save_.save();
                message_ = "PROGRESS RESET";
                messageTimer_ = 2.f;
            } else if (i == 5) {
                setState(State::MainMenu);
            }
            break;
        case State::Paused:
            if (i == 0) setState(State::Playing);
            else if (i == 1) restartRun();
            else if (i == 2) setState(State::LevelSelect);
            else if (i == 3) setState(State::MainMenu);
            else window_.close();
            break;
        case State::TowerClear:
            if (i == 0) {
                if (tower_ < 3) startTower(tower_ + 1);
                else setState(State::Credits);
            } else {
                setState(State::LevelSelect);
            }
            break;
        default: break;
    }
}

// =========================================================================== //
// Update
// =========================================================================== //
void Game::update(float dt) {
    menuTime_ += dt;
    messageTimer_ = std::max(0.f, messageTimer_ - dt);
    switch (state_) {
        case State::Playing: updatePlaying(dt); break;
        case State::BossIntro:
            introTimer_ -= dt;
            fx_.update(dt);
            updateCamera(dt);
            if (introTimer_ <= 0.f) {
                state_ = State::Playing;
                if (level_.kind == "golem") message_ = "JUMP THE SHOCKWAVES - DASH INTO THE GLOWING CORE!";
                else if (level_.kind == "furnace") message_ = "CLIMB ABOVE THE MOLTEN METAL - TOUCH ALL 3 LEVERS!";
                else if (level_.kind == "drill") message_ = "CLIMB! WATCH THE TOP OF THE SCREEN FOR DEBRIS!";
                messageTimer_ = 7.f;
            }
            break;
        case State::Credits: creditsScroll_ += dt * 40.f; break;
        default: break;
    }
}

void Game::updatePlaying(float dt) {
    using K = sf::Keyboard::Key;
    world_.time += dt;
    runTime_ += dt;
    nameTimer_ = std::max(0.f, nameTimer_ - dt);

    Input in;
    in.left = sf::Keyboard::isKeyPressed(K::Left) || sf::Keyboard::isKeyPressed(K::A);
    in.right = sf::Keyboard::isKeyPressed(K::Right) || sf::Keyboard::isKeyPressed(K::D);
    in.up = sf::Keyboard::isKeyPressed(K::Up) || sf::Keyboard::isKeyPressed(K::W);
    in.down = sf::Keyboard::isKeyPressed(K::Down) || sf::Keyboard::isKeyPressed(K::S);
    in.jumpHeld = sf::Keyboard::isKeyPressed(K::Space);
    in.jumpPressed = jumpPressed_;
    in.dashPressed = dashPressed_;
    if (!opt_.screenshot.empty()) in = Input{};  // test runs ignore the real keyboard
    if (opt_.demoInput) in.right = true;
    if (!script_.empty()) {
        // "--script" entries: frame:KEYS  (L R U D = held, J = jump held, j = jump press, x = dash press)
        std::string keys;
        bool edgeFrame = false;
        for (const auto& [f, k] : script_)
            if (f <= playFrame_) {
                keys = k;
                edgeFrame = f == playFrame_;
            }
        in = Input{};
        in.left = keys.find('L') != std::string::npos;
        in.right = keys.find('R') != std::string::npos;
        in.up = keys.find('U') != std::string::npos;
        in.down = keys.find('D') != std::string::npos;
        in.jumpHeld = keys.find('J') != std::string::npos || keys.find('j') != std::string::npos;
        in.jumpPressed = edgeFrame && keys.find('j') != std::string::npos;
        in.dashPressed = edgeFrame && keys.find('x') != std::string::npos;
    }
    ++playFrame_;
    if (!window_.hasFocus() && opt_.screenshot.empty()) in = Input{};

    level_.update(dt, world_.time);
    player_->setInput(in);
    player_->update(dt);
    for (auto& e : enemies_) e->update(dt);
    if (boss_) boss_->update(dt);

    // rising flood
    if (floodActive_) {
        floodDelay_ -= dt;
        if (floodDelay_ <= 0.f) floodY_ -= level_.floodSpeed * dt;
        if (level_.kind != "drill" && static_cast<int>(world_.time * 20.f) % 2 == 0 && world_.nearCamera({camPos_.x, floodY_}))
            fx_.steam({fx_.rnd(camPos_.x - 640.f, camPos_.x + 640.f), floodY_}, 1, 4.f);
    }

    checkPickups();
    checkHazards();
    activeHint_ = nullptr;
    sf::Vector2f pc = player_->center();
    for (const auto& h : hints_)
        if (h.zone.contains(pc)) activeHint_ = &h;

    if (player_->deathFinished()) respawn();

    // exit door
    if (!player_->isDead() && exitOpen() && exitRect_.findIntersection(player_->getBounds())) {
        if (level_.kind == "tutorial") {
            audio_->play("win");
            inTutorial_ = false;
            setState(State::MainMenu);
            message_ = "TUTORIAL COMPLETE! NOW CLIMB TOWER 1";
            messageTimer_ = 6.f;
        } else if (level_.kind == "tower") {
            audio_->play("door");
            loadLevel(level_.next);
        } else {
            finishTower();
        }
        return;
    }

    fx_.update(dt);
    updateCamera(dt);
}

bool Game::exitOpen() const {
    if (level_.kind == "tower" || level_.kind == "drill" || level_.kind == "tutorial") return true;
    return boss_ && boss_->defeated();
}

void Game::checkPickups() {
    if (player_->isDead()) return;
    sf::FloatRect pb = player_->getBounds();
    for (auto& it : items_) {
        if (it.taken) continue;
        sf::FloatRect box({it.pos.x - 12.f, it.pos.y - 26.f}, {24.f, 24.f});
        if (!box.findIntersection(pb)) continue;
        it.taken = true;
        switch (it.type) {
            case 'o':
                cogsRun_ |= 1 << it.id;
                audio_->play("cog");
                fx_.sparks(it.pos - sf::Vector2f(0.f, 12.f), 14, kGold);
                message_ = "BRASS COG FOUND!";
                messageTimer_ = 1.6f;
                break;
            case 'r':
            case 'b':
            case 'y': {
                int k = it.type == 'r' ? 0 : (it.type == 'b' ? 1 : 2);
                world_.keys[k] = true;
                audio_->play("key");
                static const char* names[] = {"RED", "BLUE", "YELLOW"};
                message_ = std::string(names[k]) + " KEYCARD - OPENS " + names[k] + " DOORS";
                messageTimer_ = 2.5f;
                break;
            }
            case 'A':
                player_->hasDash = true;
                if (level_.kind != "tutorial") {
                    save_.hasDash = true;
                    save_.save();
                }
                audio_->play("pickup");
                fx_.sparks(it.pos, 30, kCyan);
                message_ = "DASH CORE! PRESS X OR SHIFT TO DASH - SMASHES CRACKED WALLS";
                messageTimer_ = 5.f;
                break;
            case 'G':
                player_->hasWallJump = true;
                if (level_.kind != "tutorial") {
                    save_.hasWallJump = true;
                    save_.save();
                }
                audio_->play("pickup");
                fx_.sparks(it.pos, 30, kGold);
                message_ = "WALL GLOVES! HOLD TOWARD A WALL, PRESS SPACE TO WALL-JUMP";
                messageTimer_ = 5.f;
                break;
        }
    }
    for (auto& cp : checkpoints_) {
        if (cp.active) continue;
        sf::FloatRect box({cp.pos.x - 16.f, cp.pos.y - 48.f}, {32.f, 48.f});
        if (box.findIntersection(pb)) {
            for (auto& other : checkpoints_) other.active = false;
            cp.active = true;
            respawnPos_ = cp.pos;
            audio_->play("checkpoint", 0.7f);
            fx_.steam(cp.pos - sf::Vector2f(0.f, 30.f), 10, 6.f);
        }
    }
}

void Game::checkHazards() {
    if (player_->isDead()) return;
    if (boss_) boss_->interact(*player_);
    sf::FloatRect pb = player_->getBounds();
    // a few pixels of forgiveness on every side
    sf::FloatRect box({pb.position.x + 3.f, pb.position.y + 4.f}, {pb.size.x - 6.f, pb.size.y - 6.f});

    bool dead = false;
    std::string cause;
    for (const auto& e : enemies_)
        if (e->hits(box)) {
            dead = true;
            cause = std::string("hazard '") + e->kind() + "'";
            break;
        }
    if (!dead)
        for (const auto& r : level_.moltenRects())
            if (r.findIntersection(box)) dead = true, cause = "molten metal";
    if (!dead)
        if (const LadderZone* z = player_->climbingLadder(); z && z->electrified(world_.time))
            dead = true, cause = "electrified ladder";
    if (!dead && boss_ && boss_->hitsPlayer(box)) dead = true, cause = "boss";
    if (!dead && floodActive_ && pb.position.y + pb.size.y > floodY_ + 8.f) dead = true, cause = "flood";
    if (!dead && player_->feet().y > level_.heightPx() + 64.f) dead = true, cause = "fell out";

    if (dead) {
        if (!opt_.screenshot.empty())  // test runs log the cause of every death
            std::cout << "death at t=" << world_.time << " (" << player_->feet().x << "," << player_->feet().y
                      << ") by " << cause << '\n';
        player_->kill();
        ++deaths_;
    }
}

void Game::respawn() {
    level_.resetDynamic();
    player_->spawnAt(respawnPos_);
    for (auto& e : enemies_) e->onPlayerRespawn();
    if (boss_) boss_->onPlayerRespawn();
    if (floodActive_) {
        floodY_ = std::max(floodY_, respawnPos_.y + 320.f);
        floodDelay_ = std::max(floodDelay_, 1.0f);
    }
    fx_.steam(respawnPos_ - sf::Vector2f(0.f, 30.f), 12, 10.f);
}

void Game::updateCamera(float dt, bool snap) {
    sf::Vector2f target = player_->center() + sf::Vector2f(player_->facing() * 50.f, -30.f);
    if (snap) camPos_ = target;
    else camPos_ += (target - camPos_) * (1.f - std::exp(-6.f * dt));

    auto clampAxis = [](float v, float half, float size) {
        if (size <= half * 2.f) return size / 2.f;
        return std::clamp(v, half, size - half);
    };
    camPos_.x = clampAxis(camPos_.x, kViewW / 2.f, level_.widthPx());
    camPos_.y = clampAxis(camPos_.y, kViewH / 2.f, level_.heightPx());

    sf::Vector2f c = camPos_;
    if (world_.shake > 0.f) {
        c += {fx_.rnd(-1.f, 1.f) * world_.shake, fx_.rnd(-1.f, 1.f) * world_.shake};
        world_.shake = std::max(0.f, world_.shake - 40.f * std::max(dt, 1.f / 60.f));
        // shake must never reveal outside the map
        c.x = clampAxis(c.x, kViewW / 2.f, level_.widthPx());
        c.y = clampAxis(c.y, kViewH / 2.f, level_.heightPx());
    }
    camera_.setCenter({std::round(c.x), std::round(c.y)});
    world_.camCenter = camPos_;
}

// =========================================================================== //
// Rendering
// =========================================================================== //
void Game::render() {
    window_.clear(sf::Color(10, 10, 20));
    switch (state_) {
        case State::Playing:
        case State::BossIntro:
            drawWorld();
            drawHUD();
            break;
        case State::Paused:
            drawWorld();
            drawHUD();
            drawPause();
            break;
        case State::MainMenu: drawMainMenu(); break;
        case State::LevelSelect: drawLevelSelect(); break;
        case State::Settings: drawSettings(); break;
        case State::TowerClear: drawTowerClear(); break;
        case State::Credits: drawCredits(); break;
    }
}

void Game::dimScreen(std::uint8_t alpha) {
    window_.setView(uiView_);
    sf::RectangleShape r({kViewW, kViewH});
    r.setFillColor(sf::Color(6, 6, 14, alpha));
    window_.draw(r);
}

// Night city seen through the tower windows, scrolling slower than the camera.
void Game::drawParallax() {
    window_.setView(uiView_);
    sf::Sprite city(assets_.tex("bg_city"));
    float ox = (state_ == State::Playing || state_ == State::Paused || state_ == State::BossIntro) ? camPos_.x * 0.15f
                                                                                                   : menuTime_ * 12.f;
    float oy = (state_ == State::Playing || state_ == State::Paused || state_ == State::BossIntro)
                   ? std::clamp((camPos_.y - level_.heightPx() / 2.f) * 0.04f, -40.f, 0.f)
                   : 0.f;
    city.setTextureRect(sf::IntRect({static_cast<int>(ox), 0}, {640, 360}));
    city.setScale({2.f, 2.f});
    city.setPosition({0.f, oy});
    window_.draw(city);
}

void Game::drawWorld() {
    drawParallax();
    window_.setView(camera_);
    const sf::Texture& tileset = assets_.tex("tiles_" + level_.theme);
    level_.drawBackground(window_, tileset);

    // exit door
    {
        sf::Sprite door(assets_.tex("door_closed"));
        door.setPosition(exitRect_.position);
        if (!exitOpen()) door.setColor(sf::Color(110, 110, 120));
        window_.draw(door);
        if (exitOpen() && static_cast<int>(world_.time * 4.f) % 2 == 0) {
            sf::CircleShape glow(18.f);
            glow.setOrigin({18.f, 18.f});
            glow.setPosition(exitRect_.position + sf::Vector2f(32.f, 6.f));
            glow.setFillColor(sf::Color(60, 255, 120, 40));
            window_.draw(glow);
        }
    }
    // locked doors (stretched to the height of their run)
    for (const auto& d : level_.doors) {
        if (d.open) continue;
        int idx = d.ch == 'R' ? 0 : (d.ch == 'U' ? 1 : 2);
        sf::Sprite s(assets_.tex("door_locked"));
        s.setTextureRect(sf::IntRect({idx * 32, 0}, {32, 96}));
        sf::FloatRect r = d.rect();
        s.setPosition(r.position);
        s.setScale({1.f, r.size.y / 96.f});
        window_.draw(s);
    }
    // checkpoints
    for (const auto& cp : checkpoints_) {
        sf::Sprite s(assets_.tex("checkpoint"));
        s.setTextureRect(sf::IntRect({cp.active ? 32 : 0, 0}, {32, 32}));
        s.setOrigin({16.f, 32.f});
        s.setPosition(cp.pos);
        window_.draw(s);
    }
    // items
    for (const auto& it : items_) {
        if (it.taken) continue;
        float bob = std::sin(world_.time * 3.f + it.pos.x * 0.05f) * 3.f;
        if (it.type == 'o') {
            sf::Sprite s(assets_.tex("cog"));
            s.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 10.f) % 4 * 16, 0}, {16, 16}));
            s.setOrigin({8.f, 8.f});
            s.setScale({1.5f, 1.5f});
            s.setPosition(it.pos + sf::Vector2f(0.f, -16.f + bob));
            window_.draw(s);
        } else if (it.type == 'r' || it.type == 'b' || it.type == 'y') {
            int k = it.type == 'r' ? 0 : (it.type == 'b' ? 1 : 2);
            sf::Sprite s(assets_.tex("keycard"));
            s.setTextureRect(sf::IntRect({k * 16, 0}, {16, 16}));
            s.setOrigin({8.f, 8.f});
            s.setScale({1.5f, 1.5f});
            s.setPosition(it.pos + sf::Vector2f(0.f, -16.f + bob));
            window_.draw(s);
        } else {
            sf::Sprite s(assets_.tex(it.type == 'A' ? "dash_core" : "wall_gloves"));
            s.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 4.f) % 2 * 24, 0}, {24, 24}));
            s.setOrigin({12.f, 12.f});
            s.setScale({1.5f, 1.5f});
            s.setPosition(it.pos + sf::Vector2f(0.f, -22.f + bob));
            window_.draw(s);
        }
    }

    level_.drawForeground(window_, tileset, world_.time);

    // electrified ladders crackle while live
    for (const auto& z : level_.ladders) {
        if (z.kind != 'Z') continue;
        bool live = z.electrified(world_.time);
        float ph = std::fmod(world_.time + z.offset, z.period);
        bool warn = !live && ph > z.period - 0.5f;
        if (!live && !warn) continue;
        sf::RectangleShape glow({z.width * TILE, (z.rowBottom - z.rowTop + 1) * TILE});
        glow.setPosition({z.col * TILE, z.topY});
        glow.setFillColor(live ? sf::Color(80, 160, 255, 70) : sf::Color(80, 160, 255, 25));
        window_.draw(glow);
        if (live && static_cast<int>(world_.time * 40.f) % 3 == 0)
            fx_.sparks({z.centerX + fx_.rnd(-26.f, 26.f), fx_.rnd(z.topY, z.topY + glow.getSize().y)}, 1,
                       sf::Color(150, 210, 255));
    }

    // moving platforms
    for (const auto& p : level_.platforms) {
        sf::Sprite s(assets_.tex("moving_platform"));
        s.setPosition(p.pos);
        window_.draw(s);
    }

    for (auto& e : enemies_) e->draw(window_);
    if (boss_) boss_->draw(window_);
    player_->draw(window_);
    if (boss_) boss_->drawOverlay(window_);

    // rising steam flood (tower 3); the drill chase draws its own drill line
    if (floodActive_ && level_.kind != "drill" && floodY_ < level_.heightPx()) {
        sf::Sprite top(assets_.tex("steam_flood"));
        top.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 30.f), 0}, {static_cast<int>(level_.widthPx()), 64}));
        top.setPosition({0.f, floodY_ - 8.f});
        window_.draw(top);
        sf::RectangleShape body({level_.widthPx(), level_.heightPx() - floodY_ + 64.f});
        body.setPosition({0.f, floodY_ + 54.f});
        body.setFillColor(sf::Color(120, 130, 150, 240));
        window_.draw(body);
    }

    fx_.draw(window_);
    if (debugMode_) drawDebug();
}

// F1: semi-transparent red boxes over ladders / hazards, green outline for the player.
void Game::drawDebug() {
    sf::RectangleShape r;
    r.setFillColor(sf::Color(255, 40, 40, 55));
    r.setOutlineColor(sf::Color(255, 70, 70, 160));
    r.setOutlineThickness(1.f);
    for (const auto& z : level_.ladders) {
        if (z.broken) continue;
        r.setPosition(z.rect.position);
        r.setSize(z.rect.size);
        window_.draw(r);
    }
    for (const auto& e : enemies_) e->drawDebug(window_);
    if (boss_)
        for (const auto& b : boss_->debugBoxes()) {
            r.setPosition(b.position);
            r.setSize(b.size);
            window_.draw(r);
        }
    for (const auto& m : level_.moltenRects()) {
        r.setPosition(m.position);
        r.setSize(m.size);
        window_.draw(r);
    }
    sf::RectangleShape ex(exitRect_.size);
    ex.setPosition(exitRect_.position);
    ex.setFillColor(sf::Color::Transparent);
    ex.setOutlineColor(sf::Color(255, 230, 80, 180));
    ex.setOutlineThickness(1.f);
    window_.draw(ex);

    sf::FloatRect pb = player_->getBounds();
    sf::RectangleShape p(pb.size);
    p.setPosition(pb.position);
    p.setFillColor(sf::Color::Transparent);
    p.setOutlineColor(sf::Color(60, 255, 90));
    p.setOutlineThickness(1.5f);
    window_.draw(p);
}

void Game::drawHUD() {
    window_.setView(uiView_);
    const sf::Font& f = assets_.font;
    sf::Sprite icons(assets_.tex("icons"));
    icons.setScale({2.f, 2.f});

    // ---- top-left status panel ----
    ui::panel(window_, {{12.f, 12.f}, {360.f, 84.f}});
    icons.setTextureRect(sf::IntRect({16, 0}, {16, 16}));
    icons.setPosition({22.f, 20.f});
    window_.draw(icons);
    ui::text(window_, f, ui::formatTime(runTime_), 24, {60.f, 24.f}, sf::Color::White);
    icons.setTextureRect(sf::IntRect({0, 0}, {16, 16}));
    icons.setPosition({196.f, 20.f});
    window_.draw(icons);
    ui::text(window_, f, std::to_string(deaths_), 24, {234.f, 24.f}, sf::Color(255, 200, 200));

    // cogs
    sf::Sprite cog(assets_.tex("cog"));
    cog.setTextureRect(sf::IntRect({0, 0}, {16, 16}));
    cog.setScale({1.5f, 1.5f});
    for (int i = 0; i < 3; ++i) {
        cog.setPosition({22.f + i * 28.f, 60.f});
        cog.setColor((cogsRun_ >> i) & 1 ? sf::Color::White : sf::Color(60, 60, 70, 200));
        window_.draw(cog);
    }
    // keycards held
    sf::Sprite key(assets_.tex("keycard"));
    key.setScale({1.5f, 1.5f});
    float kx = 120.f;
    for (int k = 0; k < 3; ++k) {
        if (!world_.keys[k]) continue;
        key.setTextureRect(sf::IntRect({k * 16, 0}, {16, 16}));
        key.setPosition({kx, 60.f});
        window_.draw(key);
        kx += 28.f;
    }
    // abilities: dash (with recharge bar) + gloves
    if (player_->hasDash) {
        icons.setTextureRect(sf::IntRect({32, 0}, {16, 16}));
        icons.setScale({1.5f, 1.5f});
        icons.setPosition({222.f, 58.f});
        icons.setColor(player_->dashReady01() >= 1.f ? sf::Color::White : sf::Color(120, 120, 140));
        window_.draw(icons);
        sf::RectangleShape bar({std::clamp(player_->dashReady01(), 0.f, 1.f) * 40.f, 5.f});
        bar.setPosition({250.f, 68.f});
        bar.setFillColor(kCyan);
        window_.draw(bar);
        icons.setColor(sf::Color::White);
    }
    if (player_->hasWallJump) {
        icons.setTextureRect(sf::IntRect({48, 0}, {16, 16}));
        icons.setScale({1.5f, 1.5f});
        icons.setPosition({300.f, 58.f});
        window_.draw(icons);
    }

    // ---- MENU button (top-right) ----
    ui::Button menuBtn{{{kViewW - 132.f, 12.f}, {120.f, 40.f}}, "MENU", true};
    ui::button(window_, f, menuBtn, menuBtn.contains(mouseUi_), 16);

    // ---- level name banner ----
    if (nameTimer_ > 0.f) {
        std::uint8_t a = static_cast<std::uint8_t>(255 * std::min(1.f, nameTimer_));
        ui::text(window_, f, level_.name, 24, {kViewW / 2.f, 30.f}, sf::Color(255, 255, 255, a), ui::Align::Center,
                 3.f, sf::Color(20, 14, 26, a));
    }

    // ---- boss bar ----
    if (boss_ && boss_->showHealth() && !boss_->defeated()) {
        ui::panel(window_, {{kViewW / 2.f - 220.f, 64.f}, {440.f, 56.f}}, sf::Color(30, 10, 14, 220),
                  sf::Color(255, 90, 80, 200));
        ui::text(window_, f, boss_->title(), 16, {kViewW / 2.f, 72.f}, kRed, ui::Align::Center);
        for (int i = 0; i < boss_->maxHp(); ++i) {
            sf::RectangleShape pip({60.f, 12.f});
            pip.setPosition({kViewW / 2.f - boss_->maxHp() * 35.f + i * 70.f + 5.f, 98.f});
            pip.setFillColor(i < boss_->hp() ? kRed : sf::Color(60, 30, 30));
            window_.draw(pip);
        }
    }
    if (boss_ && boss_->defeated() && level_.kind != "drill")
        ui::text(window_, f, "DEFEATED! REACH THE EXIT", 16, {kViewW / 2.f, 80.f}, kGold, ui::Align::Center, 3.f);

    // ---- flood warning ----
    if (floodActive_ && !player_->isDead()) {
        float gap = floodY_ - player_->feet().y;
        if (gap < 280.f) {
            float t = 1.f - std::max(0.f, gap) / 280.f;
            sf::RectangleShape vign({kViewW, 18.f});
            vign.setPosition({0.f, kViewH - 18.f});
            vign.setFillColor(sf::Color(255, 60, 40, static_cast<std::uint8_t>(60 + 120 * t)));
            window_.draw(vign);
            if (static_cast<int>(world_.time * 4.f) % 2 == 0)
                ui::text(window_, f, level_.kind == "drill" ? "THE DRILL IS COMING!" : "STEAM RISING!", 16,
                         {kViewW / 2.f, kViewH - 110.f}, kRed, ui::Align::Center);
        }
    }

    // ---- boss intro ----
    if (state_ == State::BossIntro && boss_) {
        dimScreen(static_cast<std::uint8_t>(120 * std::min(1.f, introTimer_)));
        ui::text(window_, f, "WARNING", 24, {kViewW / 2.f, 260.f}, kRed, ui::Align::Center, 3.f);
        ui::text(window_, f, boss_->title(), 40, {kViewW / 2.f, 310.f}, sf::Color::White, ui::Align::Center, 4.f);
    }

    // ---- pickup / tutorial messages ----
    if (activeHint_ && !player_->isDead()) {
        size_t longest = 0;
        for (const auto& l : activeHint_->lines) longest = std::max(longest, l.size());
        float w = longest * 16.f + 48.f, h = activeHint_->lines.size() * 28.f + 30.f;
        float y0 = 136.f;
        ui::panel(window_, {{kViewW / 2.f - w / 2.f, y0}, {w, h}}, sf::Color(10, 24, 30, 225), kCyan);
        ui::text(window_, f, "TIP", 8, {kViewW / 2.f - w / 2.f + 10.f, y0 + 6.f}, kCyan, ui::Align::Left, 1.f);
        for (size_t i = 0; i < activeHint_->lines.size(); ++i)
            ui::text(window_, f, activeHint_->lines[i], 16, {kViewW / 2.f, y0 + 18.f + i * 28.f}, sf::Color::White,
                     ui::Align::Center, 2.f);
    }
    if (messageTimer_ > 0.f && !message_.empty()) {
        ui::text(window_, f, message_, 16, {kViewW / 2.f, activeHint_ ? 260.f : 136.f}, kGold, ui::Align::Center, 3.f);
    }

    // ---- debug readout ----
    if (debugMode_) {
        sf::Vector2f pf = player_->feet();
        char buf[160];
        std::snprintf(buf, sizeof(buf), "DEBUG (F1)  FPS %d  %s  X %d  FEET %d  TILE %d,%d", static_cast<int>(fps_ + 0.5f),
                      player_->stateName(), static_cast<int>(pf.x), static_cast<int>(pf.y), Level::cellOf(pf.x),
                      Level::cellOf(pf.y - 1.f));
        ui::text(window_, f, buf, 8, {14.f, kViewH - 20.f}, sf::Color(120, 255, 140), ui::Align::Left, 1.f);
    }
}

void Game::drawMenuButtons() {
    auto buttons = currentButtons();
    for (size_t i = 0; i < buttons.size(); ++i)
        ui::button(window_, assets_.font, buttons[i], static_cast<int>(i) == menuIndex_);
}

void Game::drawMainMenu() {
    drawParallax();
    dimScreen(110);
    const sf::Font& f = assets_.font;
    float bob = std::sin(menuTime_ * 2.f) * 4.f;
    ui::text(window_, f, "TOWER DASH", 72, {kViewW / 2.f + 4.f, 104.f + bob}, sf::Color(20, 60, 70), ui::Align::Center, 0.f);
    ui::text(window_, f, "TOWER DASH", 72, {kViewW / 2.f, 100.f + bob}, kCyan, ui::Align::Center, 5.f);
    ui::text(window_, f, "A STEAMPUNK ESCAPE", 16, {kViewW / 2.f, 200.f}, kGold, ui::Align::Center);

    // animated hero
    sf::Sprite hero(assets_.tex("SteamMan_run"));
    hero.setTextureRect(sf::IntRect({static_cast<int>(menuTime_ * 11.f) % 6 * 48, 0}, {48, 48}));
    hero.setOrigin({24.f, 24.f});
    hero.setScale({3.f, 3.f});
    hero.setPosition({kViewW / 2.f, 286.f});
    window_.draw(hero);

    drawMenuButtons();
    ui::text(window_, f, "ARROWS MOVE  SPACE JUMP  X/SHIFT DASH  UP/DOWN CLIMB  F1 DEBUG  ESC PAUSE", 8,
             {kViewW / 2.f, 680.f}, sf::Color(180, 190, 210), ui::Align::Center, 1.f);
    if (messageTimer_ > 0.f) ui::text(window_, f, message_, 16, {kViewW / 2.f, 650.f}, kGold, ui::Align::Center);
    if (save_.bestTime[0] <= 0.f && !save_.cleared[0])
        ui::text(window_, f, "< NEW? START HERE", 8, {kViewW / 2.f + 162.f, 449.f}, kGold, ui::Align::Left, 1.f);
}

void Game::drawLevelSelect() {
    drawParallax();
    dimScreen(140);
    const sf::Font& f = assets_.font;
    ui::text(window_, f, "SELECT A TOWER", 32, {kViewW / 2.f, 70.f}, kCyan, ui::Align::Center, 3.f);
    auto buttons = currentButtons();
    const sf::Color themeCol[3] = {sf::Color(90, 240, 214), sf::Color(255, 150, 40), sf::Color(80, 170, 255)};
    const char* blurb[3] = {"CRUSHERS, VENTS\nAND THE DASH CORE", "MOLTEN METAL, DRONES\nAND WALL GLOVES",
                            "ELECTRIC FENCES AND\nA RISING STEAM FLOOD"};
    for (int i = 0; i < 3; ++i) {
        const auto& b = buttons[i];
        bool hot = menuIndex_ == i;
        sf::Color border = b.enabled ? (hot ? sf::Color::White : themeCol[i]) : sf::Color(70, 70, 80);
        ui::panel(window_, b.rect, hot ? sf::Color(30, 40, 60, 235) : sf::Color(16, 18, 30, 225), border);
        sf::Vector2f o = b.rect.position;
        ui::text(window_, f, "TOWER " + std::to_string(i + 1), 16, {o.x + 180.f, o.y + 24.f}, sf::Color(200, 200, 210),
                 ui::Align::Center);
        ui::text(window_, f, b.label, 16, {o.x + 180.f, o.y + 56.f}, b.enabled ? themeCol[i] : sf::Color(90, 90, 100),
                 ui::Align::Center);
        // theme preview: a strip of that tileset
        sf::Sprite strip(assets_.tex(std::string("tiles_") + (i == 0 ? "factory" : (i == 1 ? "foundry" : "server"))));
        strip.setTextureRect(sf::IntRect({0, 0}, {256, 64}));
        strip.setScale({1.25f, 1.25f});
        strip.setPosition({o.x + 20.f, o.y + 92.f});
        if (!b.enabled) strip.setColor(sf::Color(60, 60, 70));
        window_.draw(strip);
        if (!b.enabled) {
            ui::text(window_, f, "LOCKED", 24, {o.x + 180.f, o.y + 250.f}, sf::Color(150, 150, 160), ui::Align::Center);
            ui::text(window_, f, "CLEAR TOWER " + std::to_string(i), 8, {o.x + 180.f, o.y + 290.f},
                     sf::Color(150, 150, 160), ui::Align::Center, 1.f);
            continue;
        }
        float y = o.y + 190.f;
        std::string text = blurb[i];
        size_t nl = text.find('\n');
        ui::text(window_, f, text.substr(0, nl), 8, {o.x + 180.f, y}, sf::Color(200, 205, 220), ui::Align::Center, 1.f);
        ui::text(window_, f, text.substr(nl + 1), 8, {o.x + 180.f, y + 16.f}, sf::Color(200, 205, 220), ui::Align::Center, 1.f);
        ui::text(window_, f, "BEST", 8, {o.x + 30.f, o.y + 250.f}, sf::Color(170, 170, 190));
        ui::text(window_, f, save_.bestTime[i] > 0.f ? ui::formatTimePrecise(save_.bestTime[i]) : "--:--.--", 16,
                 {o.x + 30.f, o.y + 268.f}, sf::Color::White);
        if (save_.medal[i] > 0) {
            sf::Sprite m(assets_.tex("medal"));
            m.setTextureRect(sf::IntRect({(save_.medal[i] - 1) * 24, 0}, {24, 24}));
            m.setScale({2.f, 2.f});
            m.setPosition({o.x + 280.f, o.y + 240.f});
            window_.draw(m);
        }
        sf::Sprite cog(assets_.tex("cog"));
        cog.setTextureRect(sf::IntRect({0, 0}, {16, 16}));
        cog.setScale({2.f, 2.f});
        for (int c = 0; c < 3; ++c) {
            cog.setPosition({o.x + 30.f + c * 40.f, o.y + 320.f});
            cog.setColor((save_.cogMask[i] >> c) & 1 ? sf::Color::White : sf::Color(60, 60, 70, 200));
            window_.draw(cog);
        }
        if (save_.cleared[i])
            ui::text(window_, f, "CLEARED", 8, {o.x + 250.f, o.y + 332.f}, sf::Color(120, 255, 140), ui::Align::Left, 1.f);
    }
    ui::button(window_, f, buttons[3], menuIndex_ == 3);
}

void Game::drawSettings() {
    drawParallax();
    dimScreen(150);
    ui::text(window_, assets_.font, "SETTINGS", 32, {kViewW / 2.f, 110.f}, kCyan, ui::Align::Center, 3.f);
    drawMenuButtons();
    ui::text(window_, assets_.font, "LEFT / RIGHT CHANGES VOLUME", 8, {kViewW / 2.f, 600.f}, sf::Color(180, 190, 210),
             ui::Align::Center, 1.f);
    if (messageTimer_ > 0.f) ui::text(window_, assets_.font, message_, 16, {kViewW / 2.f, 640.f}, kGold, ui::Align::Center);
}

void Game::drawPause() {
    dimScreen(170);
    ui::text(window_, assets_.font, "PAUSED", 40, {kViewW / 2.f, 150.f}, kCyan, ui::Align::Center, 3.f);
    drawMenuButtons();
}

void Game::drawTowerClear() {
    drawParallax();
    dimScreen(160);
    const sf::Font& f = assets_.font;
    ui::text(window_, f, "TOWER CLEARED!", 40, {kViewW / 2.f, 70.f}, kGold, ui::Align::Center, 4.f);
    ui::text(window_, f, towerName(tower_), 16, {kViewW / 2.f, 135.f}, kCyan, ui::Align::Center);
    ui::panel(window_, {{kViewW / 2.f - 300.f, 180.f}, {600.f, 320.f}});
    float x = kViewW / 2.f - 260.f;
    ui::text(window_, f, "TIME", 16, {x, 210.f}, sf::Color(190, 190, 210));
    ui::text(window_, f, ui::formatTimePrecise(lastTime_), 24, {x + 200.f, 206.f}, sf::Color::White);
    if (lastBest_) ui::text(window_, f, "NEW BEST!", 8, {x + 200.f, 240.f}, sf::Color(120, 255, 140), ui::Align::Left, 1.f);
    ui::text(window_, f, "DEATHS", 16, {x, 270.f}, sf::Color(190, 190, 210));
    ui::text(window_, f, std::to_string(lastDeaths_), 24, {x + 200.f, 266.f}, sf::Color(255, 200, 200));
    ui::text(window_, f, "COGS", 16, {x, 330.f}, sf::Color(190, 190, 210));
    sf::Sprite cog(assets_.tex("cog"));
    cog.setTextureRect(sf::IntRect({0, 0}, {16, 16}));
    cog.setScale({2.f, 2.f});
    for (int c = 0; c < 3; ++c) {
        cog.setPosition({x + 200.f + c * 44.f, 322.f});
        cog.setColor(c < lastCogs_ ? sf::Color::White : sf::Color(60, 60, 70, 200));
        window_.draw(cog);
    }
    ui::text(window_, f, "MEDAL", 16, {x, 410.f}, sf::Color(190, 190, 210));
    static const char* medalNames[] = {"NONE - TRY FASTER", "BRONZE", "SILVER", "GOLD", "DEVELOPER!"};
    if (lastMedal_ > 0) {
        sf::Sprite m(assets_.tex("medal"));
        m.setTextureRect(sf::IntRect({(lastMedal_ - 1) * 24, 0}, {24, 24}));
        m.setScale({3.f, 3.f});
        m.setPosition({x + 200.f, 380.f});
        window_.draw(m);
    }
    ui::text(window_, f, medalNames[std::clamp(lastMedal_, 0, 4)], 16, {x + (lastMedal_ > 0 ? 290.f : 200.f), 410.f}, kGold);
    if (towerMedals_[0] > 0.f) {
        std::string goals = "GOLD " + ui::formatTime(towerMedals_[0]) + "   SILVER " + ui::formatTime(towerMedals_[1]) +
                            "   BRONZE " + ui::formatTime(towerMedals_[2]);
        ui::text(window_, f, goals, 8, {kViewW / 2.f, 470.f}, sf::Color(170, 170, 190), ui::Align::Center, 1.f);
    }
    drawMenuButtons();
}

void Game::drawCredits() {
    drawParallax();
    dimScreen(170);
    const sf::Font& f = assets_.font;
    const char* lines[] = {"TOWER DASH", "", "YOU ESCAPED THE TOWERS!", "", "DESIGN, CODE, PIXEL ART & CHIPTUNES",
                           "GENERATED FOR THIS PROJECT", "", "BUILT WITH C++17 AND SFML 3.0", "",
                           "FONT: PRESS START 2P (OFL)", "BY CODEMAN38", "", "THANKS FOR PLAYING", "",
                           "PRESS ENTER"};
    const int n = static_cast<int>(sizeof(lines) / sizeof(lines[0]));
    // scroll up until the last line rests near the bottom of the screen
    float maxScroll = kViewH + (n - 1) * 46.f - 620.f;
    float y = kViewH - std::min(creditsScroll_, maxScroll);
    for (int i = 0; i < n; ++i, y += 46.f) {
        if (y < -40.f || y > kViewH) continue;
        bool title = i == 0;
        ui::text(window_, f, lines[i], title ? 32 : 16, {kViewW / 2.f, y}, title ? kCyan : sf::Color::White,
                 ui::Align::Center, 2.f);
    }
}
