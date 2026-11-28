// Boss.cpp - boss behaviour.
#include "Boss.hpp"

#include "Assets.hpp"
#include "Audio.hpp"
#include "Enemy.hpp"
#include "Level.hpp"
#include "Particles.hpp"
#include "Player.hpp"

#include <algorithm>
#include <cmath>

// =========================================================================== //
// Steam golem
// =========================================================================== //
SteamGolem::SteamGolem(World& w, const Assets& a, sf::Vector2f anchor, std::vector<SteamVent*> vents)
    : Boss(w), sprite_(a.tex("boss_golem")), wave_(a.tex("shockwave")), anchor_(anchor), vents_(std::move(vents)) {
    sprite_.setTextureRect(sf::IntRect({0, 0}, {96, 96}));
    sprite_.setOrigin({48.f, 96.f});
    sprite_.setScale({2.f, 2.f});
    sprite_.setPosition(anchor_);
    wave_.setOrigin({16.f, 24.f});
    wave_.setScale({1.5f, 1.5f});
}

sf::FloatRect SteamGolem::bodyBox() const { return {{anchor_.x - 60.f, anchor_.y - 150.f}, {120.f, 150.f}}; }
sf::FloatRect SteamGolem::coreBox() const { return {{anchor_.x - 26.f, anchor_.y - 106.f}, {52.f, 52.f}}; }

void SteamGolem::onPlayerRespawn() {
    waves_.clear();
    if (state_ != State::Dying && state_ != State::Dead) {
        state_ = State::Idle;
        timer_ = 1.5f;
    }
}

void SteamGolem::update(float dt) {
    timer_ -= dt;
    const int ph = phaseNo();
    const float waveSpeed = 300.f + 80.f * (ph - 1);

    for (auto& wv : waves_) wv.x -= wv.speed * dt;
    waves_.erase(std::remove_if(waves_.begin(), waves_.end(), [](const Wave& wv) { return wv.x < 20.f; }), waves_.end());

    switch (state_) {
        case State::Idle:
            if (timer_ <= 0.f) {
                state_ = State::Windup;
                stompsLeft_ = ph;
                timer_ = 0.75f - 0.12f * (ph - 1);
            }
            break;
        case State::Windup:
            if (timer_ <= 0.f) {
                state_ = State::Slam;
                timer_ = 0.4f;
                waves_.push_back({anchor_.x - 70.f, waveSpeed});
                world_.audio->play("crush");
                world_.shake = std::max(world_.shake, 10.f);
                world_.fx->dust({anchor_.x - 70.f, anchor_.y}, 16);
                world_.fx->dust({anchor_.x + 70.f, anchor_.y}, 16);
                --stompsLeft_;
            }
            break;
        case State::Slam:
            if (timer_ <= 0.f) {
                if (stompsLeft_ > 0) {
                    state_ = State::Windup;
                    timer_ = 0.45f;
                } else {
                    state_ = State::Volley;
                    timer_ = 2.4f;
                    // vent volley: phase 1 sweeps away from the golem, phase 2 sweeps
                    // toward it (faster), phase 3 fires alternate vents together
                    const size_t n = vents_.size();
                    for (size_t i = 0; i < n; ++i) {
                        float delay = 0.f;
                        if (ph == 1) delay = 0.4f * static_cast<float>(n - 1 - i);
                        else if (ph == 2) delay = 0.3f * static_cast<float>(i);
                        else delay = (i % 2 == 0) ? 0.f : 1.1f;
                        vents_[i]->trigger(delay);
                    }
                }
            }
            break;
        case State::Volley:
            if (timer_ <= 0.f) {
                state_ = State::Exposed;
                timer_ = 2.6f - 0.3f * (ph - 1);
                world_.audio->play("steam", 0.8f, 0.7f);
            }
            break;
        case State::Exposed:
            if (static_cast<int>(world_.time * 30.f) % 3 == 0)
                world_.fx->steam({anchor_.x, anchor_.y - 190.f}, 1, 6.f);
            if (timer_ <= 0.f) {
                state_ = State::Idle;
                timer_ = 0.9f;
            }
            break;
        case State::Hurt:
            if (timer_ <= 0.f) {
                state_ = State::Idle;
                timer_ = 1.2f;
            }
            break;
        case State::Dying:
            if (static_cast<int>(world_.time * 20.f) % 2 == 0) {
                sf::Vector2f p{anchor_.x + world_.fx->rnd(-70, 70), anchor_.y - world_.fx->rnd(10, 180)};
                world_.fx->sparks(p, 6);
                world_.fx->steam(p, 3, 10.f);
            }
            world_.shake = std::max(world_.shake, 4.f);
            if (timer_ <= 0.f) {
                state_ = State::Dead;
                defeated_ = true;
                world_.fx->rubble({anchor_.x, anchor_.y - 90.f}, 50, sf::Color(150, 98, 52));
                world_.fx->steam({anchor_.x, anchor_.y - 90.f}, 40, 60.f);
                world_.audio->play("break");
                world_.audio->play("win");
                world_.shake = 14.f;
            }
            break;
        case State::Dead: break;
    }

    int frame = 0;
    if (state_ == State::Windup) frame = 1;
    else if (state_ == State::Slam) frame = 2;
    else if (state_ == State::Exposed) frame = 3;
    sprite_.setTextureRect(sf::IntRect({frame * 96, 0}, {96, 96}));
    float sx = 0.f;
    if (state_ == State::Windup || state_ == State::Dying) sx = std::sin(world_.time * 70.f) * 2.f;
    sprite_.setPosition(anchor_ + sf::Vector2f(sx, 0.f));
    if (state_ == State::Hurt) sprite_.setColor(static_cast<int>(timer_ * 20.f) % 2 ? sf::Color(255, 90, 90) : sf::Color::White);
    else sprite_.setColor(sf::Color::White);
}

void SteamGolem::draw(sf::RenderWindow& window) {
    if (state_ != State::Dead) window.draw(sprite_);
    for (const auto& wv : waves_) {
        wave_.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 14.f) % 2 * 32, 0}, {32, 24}));
        wave_.setPosition({wv.x, anchor_.y});
        window.draw(wave_);
    }
}

bool SteamGolem::interact(Player& p) {
    if (state_ != State::Exposed || !p.isDashing()) return false;
    sf::FloatRect pb = p.getBounds();
    if (!coreBox().findIntersection(pb) && !bodyBox().findIntersection(pb)) return false;
    --hp_;
    p.knockback(-1.f);
    world_.audio->play("boss_hit");
    world_.shake = 12.f;
    world_.fx->sparks({anchor_.x, anchor_.y - 80.f}, 30, sf::Color(140, 240, 255));
    if (hp_ <= 0) {
        state_ = State::Dying;
        timer_ = 2.2f;
        waves_.clear();
    } else {
        state_ = State::Hurt;
        timer_ = 1.0f;
    }
    return true;
}

bool SteamGolem::hitsPlayer(const sf::FloatRect& box) const {
    for (const auto& wv : waves_)
        if (sf::FloatRect({wv.x - 16.f, anchor_.y - 26.f}, {32.f, 26.f}).findIntersection(box)) return true;
    if (state_ == State::Hurt || state_ == State::Dying || state_ == State::Dead) return false;
    return bodyBox().findIntersection(box).has_value();
}

std::vector<sf::FloatRect> SteamGolem::debugBoxes() const {
    std::vector<sf::FloatRect> out;
    if (state_ != State::Dead) out.push_back(bodyBox());
    if (state_ == State::Exposed) out.push_back(coreBox());
    for (const auto& wv : waves_) out.push_back({{wv.x - 16.f, anchor_.y - 26.f}, {32.f, 26.f}});
    return out;
}

// =========================================================================== //
// Furnace guardian
// =========================================================================== //
FurnaceGuardian::FurnaceGuardian(World& w, const Assets& a, sf::Vector2f topCentre, float floorY,
                                 std::vector<sf::Vector2f> levers)
    : Boss(w), assets_(a), sprite_(a.tex("boss_furnace")), lever_(a.tex("lever")), fireball_(a.tex("fireball")),
      flood_(a.tex("molten_flood")), top_(topCentre), floorY_(floorY), floodY_(floorY + 48.f) {
    sprite_.setTextureRect(sf::IntRect({0, 0}, {128, 96}));
    sprite_.setOrigin({64.f, 0.f});
    sprite_.setScale({2.f, 2.f});
    sprite_.setPosition(top_);
    lever_.setOrigin({16.f, 32.f});
    fireball_.setOrigin({8.f, 8.f});
    fireball_.setScale({1.5f, 1.5f});
    for (auto& p : levers) levers_.push_back({p, false});
    maxHp_ = hp_ = static_cast<int>(levers_.size());
}

void FurnaceGuardian::onPlayerRespawn() {
    shots_.clear();
    if (!defeated_) {
        floodY_ = floorY_ + 48.f;  // drain instantly so you never respawn inside the metal
        state_ = State::Calm;
        timer_ = 3.5f;
        shotTimer_ = 2.f;
    }
}

void FurnaceGuardian::update(float dt) {
    timer_ -= dt;
    hurt_ = std::max(0.f, hurt_ - dt);
    const int ph = phaseNo();
    const float targets[3] = {floorY_ - 128.f, floorY_ - 192.f, floorY_ - 224.f};
    const float rest = floorY_ + 48.f;

    if (defeated_) {
        floodY_ = std::min(rest, floodY_ + 140.f * dt);
    } else {
        switch (state_) {
            case State::Calm:
                if (timer_ <= 0.f) {
                    state_ = State::Rise;
                    world_.audio->play("steam", 0.8f, 0.6f);
                }
                break;
            case State::Rise:
                floodY_ -= 85.f * dt;
                if (floodY_ <= targets[ph - 1]) {
                    floodY_ = targets[ph - 1];
                    state_ = State::Hold;
                    timer_ = 2.6f;
                }
                break;
            case State::Hold:
                floodY_ = targets[ph - 1] + std::sin(world_.time * 3.f) * 3.f;
                if (timer_ <= 0.f) state_ = State::Drain;
                break;
            case State::Drain:
                floodY_ += 110.f * dt;
                if (floodY_ >= rest) {
                    floodY_ = rest;
                    state_ = State::Calm;
                    timer_ = 4.2f - 0.5f * (ph - 1);
                }
                break;
        }
        // fireballs aimed at the player
        shotTimer_ -= dt;
        if (shotTimer_ <= 0.f && !world_.player->isDead()) {
            shotTimer_ = 1.35f - 0.25f * (ph - 1);
            sf::Vector2f mouth = top_ + sf::Vector2f(0.f, 120.f);
            sf::Vector2f d = world_.player->center() - mouth;
            float len = std::max(1.f, std::hypot(d.x, d.y));
            shots_.push_back({mouth, d / len * (190.f + 25.f * ph), 7.f});
            world_.audio->play("shoot", 0.5f, 0.5f);
        }
    }

    const Level& L = *world_.level;
    for (auto& s : shots_) {
        s.pos += s.vel * dt;
        s.life -= dt;
        if (L.solidAtPoint(s.pos) || s.pos.y > floodY_) {
            s.life = 0.f;
            world_.fx->sparks(s.pos, 6, sf::Color(255, 150, 50));
        }
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Fireball& f) { return f.life <= 0.f; }), shots_.end());

    // bubbling surface
    if (floodY_ < floorY_ && static_cast<int>(world_.time * 30.f) % 3 == 0)
        world_.fx->emit({world_.fx->rnd(32.f, L.widthPx() - 32.f), floodY_}, {0.f, -60.f}, 0.5f, 3.f,
                        sf::Color(255, 200, 80), 200.f);

    int frame = hurt_ > 0.f ? 2 : (shotTimer_ < 0.25f && !defeated_ ? 1 : 0);
    sprite_.setTextureRect(sf::IntRect({frame * 128, 0}, {128, 96}));
    sprite_.setColor(defeated_ ? sf::Color(90, 80, 80) : sf::Color::White);
}

bool FurnaceGuardian::interact(Player& p) {
    if (defeated_) return false;
    for (auto& lv : levers_) {
        if (lv.pulled) continue;
        sf::FloatRect box({lv.pos.x - 16.f, lv.pos.y - 32.f}, {32.f, 32.f});
        if (!box.findIntersection(p.getBounds())) continue;
        lv.pulled = true;
        --hp_;
        hurt_ = 1.0f;
        world_.audio->play("boss_hit");
        world_.shake = 10.f;
        world_.fx->sparks(top_ + sf::Vector2f(0.f, 100.f), 30, sf::Color(255, 180, 80));
        if (hp_ <= 0) {
            defeated_ = true;
            shots_.clear();
            world_.audio->play("win");
            world_.fx->steam(top_ + sf::Vector2f(0.f, 100.f), 50, 100.f);
        }
        return true;
    }
    return false;
}

bool FurnaceGuardian::hitsPlayer(const sf::FloatRect& box) const {
    if (box.position.y + box.size.y > floodY_ + 6.f) return true;
    for (const auto& s : shots_)
        if (sf::FloatRect({s.pos.x - 8.f, s.pos.y - 8.f}, {16.f, 16.f}).findIntersection(box)) return true;
    return false;
}

std::vector<sf::FloatRect> FurnaceGuardian::debugBoxes() const {
    std::vector<sf::FloatRect> out;
    for (const auto& s : shots_) out.push_back({{s.pos.x - 8.f, s.pos.y - 8.f}, {16.f, 16.f}});
    out.push_back({{0.f, floodY_ + 6.f}, {world_.level->widthPx(), 12.f}});
    return out;
}

void FurnaceGuardian::draw(sf::RenderWindow& window) {
    window.draw(sprite_);
    for (const auto& lv : levers_) {
        lever_.setTextureRect(sf::IntRect({lv.pulled ? 32 : 0, 0}, {32, 32}));
        lever_.setPosition(lv.pos);
        window.draw(lever_);
    }
    for (const auto& s : shots_) {
        fireball_.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 12.f) % 2 * 16, 0}, {16, 16}));
        fireball_.setPosition(s.pos);
        window.draw(fireball_);
    }
}

void FurnaceGuardian::drawOverlay(sf::RenderWindow& window) {
    float bottom = world_.level->heightPx();
    if (floodY_ >= bottom) return;
    int w = static_cast<int>(world_.level->widthPx());
    flood_.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 40.f), 0}, {w, 64}));
    flood_.setPosition({0.f, floodY_ - 8.f});
    window.draw(flood_);
    sf::RectangleShape body({static_cast<float>(w), bottom - floodY_ + 8.f});
    body.setPosition({0.f, floodY_ + 54.f});
    body.setFillColor(sf::Color(170, 40, 10, 250));
    window.draw(body);
}

// =========================================================================== //
// Drill chase
// =========================================================================== //
DrillChase::DrillChase(World& w, const Assets& a, const float* floodY)
    : Boss(w), floodY_(floodY), drill_(a.tex("boss_drill")), rock_(a.tex("debris")) {
    drill_.setOrigin({32.f, 0.f});
    rock_.setOrigin({16.f, 16.f});
    hp_ = maxHp_ = 1;
}

void DrillChase::update(float dt) {
    const Level& L = *world_.level;
    spawnTimer_ -= dt;
    if (spawnTimer_ <= 0.f && !world_.player->isDead()) {
        spawnTimer_ = world_.fx->rnd(0.9f, 1.5f);
        float x = world_.fx->rnd(48.f, L.widthPx() - 48.f);
        // bias toward the player so it matters
        if (world_.fx->rnd(0.f, 1.f) < 0.5f) x = std::clamp(world_.player->center().x + world_.fx->rnd(-60, 60), 48.f, L.widthPx() - 48.f);
        rocks_.push_back({{x, world_.camCenter.y - 380.f}, 0.f, 0.7f, world_.fx->rnd(-4, 4), static_cast<int>(world_.fx->rnd(0, 1.99f))});
    }
    for (auto& r : rocks_) {
        if (r.warn > 0.f) {
            r.warn -= dt;
            r.pos.y = world_.camCenter.y - 380.f;
            continue;
        }
        r.vy += 700.f * dt;
        r.pos.y += r.vy * dt;
        if (L.solidAtPoint(r.pos + sf::Vector2f(0.f, 12.f)) || r.pos.y > *floodY_) {
            r.vy = -1.f;
            world_.fx->rubble(r.pos, 8, sf::Color(110, 100, 96));
            if (world_.nearCamera(r.pos)) world_.audio->play("crush", 0.35f, 1.4f);
        }
    }
    rocks_.erase(std::remove_if(rocks_.begin(), rocks_.end(), [](const Rock& r) { return r.vy < 0.f; }), rocks_.end());

    if (*floodY_ < L.heightPx() && static_cast<int>(world_.time * 30.f) % 2 == 0)
        world_.fx->rubble({world_.fx->rnd(0.f, L.widthPx()), *floodY_ - 10.f}, 1, sf::Color(120, 110, 100));
    world_.shake = std::max(world_.shake, 1.5f);
}

void DrillChase::draw(sf::RenderWindow& window) {
    sf::RectangleShape warnBar({4.f, 26.f});
    warnBar.setFillColor(sf::Color(255, 60, 60, 220));
    for (const auto& r : rocks_) {
        if (r.warn > 0.f) {
            // telegraph: blinking marker at the top of the screen
            if (static_cast<int>(r.warn * 12.f) % 2 == 0) {
                warnBar.setPosition({r.pos.x - 2.f, world_.camCenter.y - 352.f});
                window.draw(warnBar);
            }
            continue;
        }
        rock_.setTextureRect(sf::IntRect({r.variant * 32, 0}, {32, 32}));
        rock_.setRotation(sf::degrees(r.pos.y * r.spin));
        rock_.setPosition(r.pos);
        window.draw(rock_);
    }
}

void DrillChase::drawOverlay(sf::RenderWindow& window) {
    const Level& L = *world_.level;
    float y = *floodY_;
    if (y >= L.heightPx() + 64.f) return;
    // machine body below the bits
    sf::RectangleShape body({L.widthPx(), 800.f});
    body.setPosition({0.f, y + 56.f});
    body.setFillColor(sf::Color(40, 42, 52));
    window.draw(body);
    sf::RectangleShape stripe({L.widthPx(), 10.f});
    stripe.setPosition({0.f, y + 56.f});
    stripe.setFillColor(sf::Color(232, 190, 44));
    window.draw(stripe);
    int frame = static_cast<int>(world_.time * 16.f) % 2;
    for (float x = 32.f; x < L.widthPx(); x += 64.f) {
        drill_.setTextureRect(sf::IntRect({frame * 64, 0}, {64, 64}));
        drill_.setPosition({x, y - 4.f + std::sin(world_.time * 30.f + x) * 2.f});
        window.draw(drill_);
    }
}

bool DrillChase::hitsPlayer(const sf::FloatRect& box) const {
    for (const auto& r : rocks_)
        if (r.warn <= 0.f && sf::FloatRect({r.pos.x - 11.f, r.pos.y - 11.f}, {22.f, 22.f}).findIntersection(box))
            return true;
    return false;  // the drill line itself is handled by Game's flood check
}

std::vector<sf::FloatRect> DrillChase::debugBoxes() const {
    std::vector<sf::FloatRect> out;
    for (const auto& r : rocks_)
        if (r.warn <= 0.f) out.push_back({{r.pos.x - 11.f, r.pos.y - 11.f}, {22.f, 22.f}});
    return out;
}
