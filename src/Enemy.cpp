// Enemy.cpp - hazard behaviour + drawing.
#include "Enemy.hpp"

#include "Assets.hpp"
#include "Audio.hpp"
#include "Particles.hpp"
#include "Player.hpp"

#include <algorithm>
#include <cmath>

// --------------------------------------------------------------------------- //
Enemy::Enemy(const sf::Texture& tex, World& world, const EntitySpec& spec)
    : Entity(tex), world_(world), spec_(spec) {
    period_ = std::max(0.2f, spec.num("period", 2.f));
    offset_ = spec.num("offset", 0.f);
    on_ = spec.num("on", 1.f);
}

float Enemy::phase() const {
    float p = std::fmod(world_.time + offset_, period_);
    return p < 0 ? p + period_ : p;
}

bool Enemy::hits(const sf::FloatRect& box) const {
    for (const auto& h : hazardBoxes())
        if (h.findIntersection(box)) return true;
    return false;
}

void Enemy::drawDebug(sf::RenderWindow& window) const {
    sf::RectangleShape r;
    r.setFillColor(sf::Color(255, 40, 40, 80));
    r.setOutlineColor(sf::Color(255, 60, 60, 200));
    r.setOutlineThickness(1.f);
    for (const auto& h : hazardBoxes()) {
        r.setPosition(h.position);
        r.setSize(h.size);
        window.draw(r);
    }
}

// --------------------------------------------------------------------------- //
Spikes::Spikes(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("spikes"), w, s) {
    sprite.setPosition({s.col * TILE - 8.f, (s.row + 1) * TILE - 24.f});
}

std::vector<sf::FloatRect> Spikes::hazardBoxes() const {
    return {{{spec_.col * TILE + 4.f, (spec_.row + 1) * TILE - 15.f}, {TILE - 8.f, 15.f}}};
}

// --------------------------------------------------------------------------- //
PatrolBot::PatrolBot(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("patrol_bot"), w, s) {
    pos_ = s.groundPos();
    speed_ = s.num("speed", 85.f);
    const Level& L = *w.level;
    int ca = s.has("a") ? static_cast<int>(s.num("a", s.col)) : s.col;
    int cb = s.has("b") ? static_cast<int>(s.num("b", s.col)) : s.col;
    if (!s.has("a"))  // auto range: walk until a wall or an edge
        while (ca - 1 > 0 && !L.solid(ca - 1, s.row) && (L.solid(ca - 1, s.row + 1) || L.oneWay(ca - 1, s.row + 1))) --ca;
    if (!s.has("b"))
        while (cb + 1 < L.W - 1 && !L.solid(cb + 1, s.row) && (L.solid(cb + 1, s.row + 1) || L.oneWay(cb + 1, s.row + 1))) ++cb;
    minX_ = (ca + 0.5f) * TILE;
    maxX_ = (cb + 0.5f) * TILE;
    sprite.setOrigin({16.f, 32.f});
    sprite.setTextureRect(sf::IntRect({0, 0}, {32, 32}));
}

void PatrolBot::update(float dt) {
    pos_.x += dir_ * speed_ * dt;
    if (pos_.x > maxX_) { pos_.x = maxX_; dir_ = -1; }
    if (pos_.x < minX_) { pos_.x = minX_; dir_ = 1; }
    anim_ += dt;
    sprite.setTextureRect(sf::IntRect({static_cast<int>(anim_ * 8.f) % 2 * 32, 0}, {32, 32}));
    sprite.setScale({static_cast<float>(dir_), 1.f});
    sprite.setPosition(pos_);
}

std::vector<sf::FloatRect> PatrolBot::hazardBoxes() const {
    return {{{pos_.x - 11.f, pos_.y - 24.f}, {22.f, 24.f}}};
}

// --------------------------------------------------------------------------- //
Drone::Drone(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("drone"), w, s) {
    home_ = pos_ = {(s.col + 0.5f) * TILE, (s.row + 0.5f) * TILE};
    cooldown_ = offset_;
    sprite.setOrigin({16.f, 18.f});
}

void Drone::onPlayerRespawn() {
    pos_ = home_;
    state_ = State::Hover;
    cooldown_ = 2.5f;  // grace period after a respawn
}

void Drone::update(float dt) {
    timer_ += dt;
    cooldown_ -= dt;
    const Player& p = *world_.player;
    sf::Vector2f pc = p.center();
    switch (state_) {
        case State::Hover: {
            pos_ = home_ + sf::Vector2f(std::sin(world_.time * 1.3f + home_.x) * 10.f, std::sin(world_.time * 2.6f) * 5.f);
            // must be close, roughly level and in clear line of sight (never through floors)
            bool near = std::abs(pc.x - home_.x) < 220.f && std::abs(pc.y - home_.y) < 110.f &&
                        world_.level->lineClear(pos_, pc);
            if (near && cooldown_ <= 0.f && !p.isDead()) {
                state_ = State::Warn;
                timer_ = 0.f;
                target_ = pc;
            }
            break;
        }
        case State::Warn:
            if (timer_ > 0.45f) {
                state_ = State::Swoop;
                timer_ = 0.f;
                target_ = pc;  // lock the target at the end of the warning
                if (world_.nearCamera(pos_)) world_.audio->play("shoot", 0.5f, 0.6f);
            }
            break;
        case State::Swoop: {
            sf::Vector2f d = target_ - pos_;
            float len = std::hypot(d.x, d.y);
            float step = 270.f * dt;
            sf::Vector2f nextPos = len > 0.f ? pos_ + d / len * step : pos_;
            if (len <= step || timer_ > 1.4f || world_.level->solidAtPoint(nextPos)) {
                state_ = State::Return;  // reached the target or hit a wall
                timer_ = 0.f;
            } else {
                pos_ = nextPos;
            }
            break;
        }
        case State::Return: {
            sf::Vector2f d = home_ - pos_;
            float len = std::hypot(d.x, d.y);
            float step = 110.f * dt;
            if (len <= step) {
                pos_ = home_;
                state_ = State::Hover;
                cooldown_ = 1.6f;
            } else {
                pos_ += d / len * step;
            }
            break;
        }
    }
    sprite.setTextureRect(sf::IntRect({static_cast<int>(world_.time * 20.f) % 2 * 32, 0}, {32, 32}));
    sprite.setPosition(pos_);
}

void Drone::draw(sf::RenderWindow& window) {
    if (state_ == State::Warn && static_cast<int>(timer_ * 16.f) % 2 == 0) sprite.setColor(sf::Color(255, 120, 120));
    else sprite.setColor(sf::Color::White);
    window.draw(sprite);
}

std::vector<sf::FloatRect> Drone::hazardBoxes() const {
    return {{{pos_.x - 10.f, pos_.y - 8.f}, {20.f, 16.f}}};
}

// --------------------------------------------------------------------------- //
Turret::Turret(const Assets& a, World& w, const EntitySpec& s)
    : Enemy(a.tex("turret"), w, s), boltTex_(a.tex("bolt")) {
    std::string d = s.str("dir", "");
    if (d == "L") dir_ = -1;
    else if (d == "R") dir_ = 1;
    else dir_ = w.level->solid(s.col - 1, s.row) ? 1 : -1;
    sf::Vector2f c{(s.col + 0.5f) * TILE, (s.row + 0.5f) * TILE};
    sprite.setOrigin({16.f, 16.f});
    sprite.setPosition(c);
    sprite.setScale({static_cast<float>(dir_), 1.f});
    muzzle_ = c + sf::Vector2f(dir_ * 14.f, -1.f);
    range_ = s.num("range", 16.f) * TILE;
    lastPhase_ = phase();
}

void Turret::update(float dt) {
    float ph = phase();
    if (ph < lastPhase_) {  // wrapped -> fire
        bolts_.push_back({muzzle_, dir_ * 270.f, 0.f});
        flash_ = 0.08f;
        if (world_.nearCamera(muzzle_)) world_.audio->play("shoot", 0.6f);
    }
    lastPhase_ = ph;
    flash_ = std::max(0.f, flash_ - dt);
    const Level& L = *world_.level;
    for (auto& b : bolts_) {
        b.pos.x += b.vx * dt;
        b.travelled += std::abs(b.vx) * dt;
        if (b.travelled > range_) {
            b.vx = 0.f;  // fizzles out quietly
            if (world_.nearCamera(b.pos)) world_.fx->steam(b.pos, 2, 3.f);
        } else if (L.solidAtPoint(b.pos) || b.pos.x < 0 || b.pos.x > L.widthPx()) {
            b.vx = 0.f;
            if (world_.nearCamera(b.pos)) world_.fx->sparks(b.pos, 5, sf::Color(255, 160, 60));
        }
    }
    bolts_.erase(std::remove_if(bolts_.begin(), bolts_.end(), [](const Bolt& b) { return b.vx == 0.f; }), bolts_.end());
    sprite.setTextureRect(sf::IntRect({flash_ > 0.f ? 32 : 0, 0}, {32, 32}));
}

void Turret::draw(sf::RenderWindow& window) {
    window.draw(sprite);
    sf::Sprite bs(boltTex_);
    bs.setOrigin({8.f, 4.f});
    for (const auto& b : bolts_) {
        bs.setPosition(b.pos);
        bs.setScale({b.vx > 0 ? 1.f : -1.f, 1.f});
        window.draw(bs);
    }
}

std::vector<sf::FloatRect> Turret::hazardBoxes() const {
    std::vector<sf::FloatRect> out;
    for (const auto& b : bolts_) out.push_back({{b.pos.x - 6.f, b.pos.y - 3.f}, {12.f, 6.f}});
    return out;
}

// --------------------------------------------------------------------------- //
SteamVent::SteamVent(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("steam_vent"), w, s) {
    boss_ = s.num("boss", 0.f) > 0.f;
    base_ = s.groundPos();
    sprite.setOrigin({16.f, 128.f});
    sprite.setPosition(base_);
    sprite.setTextureRect(sf::IntRect({0, 0}, {32, 128}));
}

void SteamVent::trigger(float delay) { bossTimer_ = -delay; }

int SteamVent::state() const {
    if (boss_) {
        // bossTimer_: <= -999 dormant, < 0 waiting for its delay, then warn 0.5s, then blast for on_ s
        if (bossTimer_ <= -999.f || bossTimer_ < 0.f) return 0;
        if (bossTimer_ < 0.5f) return 1;
        if (bossTimer_ < 0.5f + on_) return 2;
        return 0;
    }
    float ph = phase();
    if (ph >= period_ - on_) return 2;
    if (ph >= period_ - on_ - 0.5f) return 1;
    return 0;
}

void SteamVent::update(float dt) {
    if (boss_ && bossTimer_ > -999.f) {
        bossTimer_ += dt;
        if (bossTimer_ > 0.5f + on_) bossTimer_ = -1000.f;  // finished -> dormant again
    }
    int st = state();
    if (st == 2 && lastState_ != 2 && world_.nearCamera(base_)) world_.audio->play("steam", 0.55f);
    if (st == 1 && world_.nearCamera(base_) && static_cast<int>(world_.time * 30.f) % 4 == 0)
        world_.fx->steam(base_ - sf::Vector2f(0.f, 10.f), 1, 5.f);
    lastState_ = st;
    int frame = st == 0 ? 0 : (st == 1 ? 1 : 2 + static_cast<int>(world_.time * 12.f) % 2);
    sprite.setTextureRect(sf::IntRect({frame * 32, 0}, {32, 128}));
}

std::vector<sf::FloatRect> SteamVent::hazardBoxes() const {
    if (state() != 2) return {};
    return {{{base_.x - 11.f, base_.y - 128.f}, {22.f, 118.f}}};
}

// --------------------------------------------------------------------------- //
Crusher::Crusher(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("crusher"), w, s) {
    mount_ = s.cellTopLeft();
    const Level& L = *w.level;
    int r = s.row + 1;
    while (r < L.H && !L.solid(s.col, r) && !L.solid(s.col + 1, r)) ++r;
    travel_ = std::max(0.f, r * TILE - (mount_.y + TILE));
    period_ = std::max(period_, 1.7f);
}

void Crusher::update(float) {
    float ph = phase();
    float waitEnd = period_ - 1.1f;
    lethal_ = false;
    shakeX_ = 0.f;
    if (ph < waitEnd) {
        extend_ = 0.f;
        slammed_ = false;
        if (ph > waitEnd - 0.35f) shakeX_ = std::sin(world_.time * 80.f) * 1.5f;  // telegraph
    } else if (ph < waitEnd + 0.15f) {
        extend_ = travel_ * (ph - waitEnd) / 0.15f;
        lethal_ = true;
    } else if (ph < waitEnd + 0.55f) {
        extend_ = travel_;
        lethal_ = true;
        if (!slammed_) {
            slammed_ = true;
            sf::Vector2f hit{mount_.x + 32.f, mount_.y + TILE + travel_};
            if (world_.nearCamera(hit)) {
                world_.audio->play("crush", 0.7f);
                world_.fx->dust(hit, 12);
                world_.fx->sparks(hit, 6);
                world_.shake = std::max(world_.shake, 3.f);
            }
        }
    } else {
        extend_ = travel_ * (1.f - (ph - waitEnd - 0.55f) / 0.55f);
    }
}

void Crusher::draw(sf::RenderWindow& window) {
    // shaft segments from the mount down to the head
    sf::Sprite shaft = sprite;
    shaft.setTextureRect(sf::IntRect({64, 0}, {16, 32}));
    for (float y = 0.f; y < extend_; y += 32.f) {
        float h = std::min(32.f, extend_ - y);
        shaft.setTextureRect(sf::IntRect({64, 0}, {16, static_cast<int>(std::ceil(h))}));
        shaft.setPosition({mount_.x + 24.f + shakeX_, mount_.y + 8.f + y});
        window.draw(shaft);
    }
    sf::Sprite head = sprite;
    head.setTextureRect(sf::IntRect({0, 0}, {64, 32}));
    head.setPosition({mount_.x + shakeX_, mount_.y + extend_});
    window.draw(head);
}

std::vector<sf::FloatRect> Crusher::hazardBoxes() const {
    if (!lethal_) return {};
    return {{{mount_.x + 3.f, mount_.y + extend_ + 4.f}, {58.f, 28.f}}};
}

// --------------------------------------------------------------------------- //
ElectricFence::ElectricFence(const Assets& a, World& w, const EntitySpec& s) : Enemy(a.tex("electric_fence"), w, s) {
    base_ = s.groundPos();
    const Level& L = *w.level;
    int r = s.row - 1;
    while (r >= 0 && !L.solid(s.col, r)) --r;
    topY_ = (r + 1) * TILE;
}

bool ElectricFence::active() const { return phase() < on_; }

void ElectricFence::update(float) {
    bool a = active();
    if (a && !wasActive_ && world_.nearCamera(base_)) world_.audio->play("zap", 0.35f);
    if (a && world_.nearCamera(base_) && static_cast<int>(world_.time * 60.f) % 7 == 0)
        world_.fx->sparks({base_.x, topY_ + (base_.y - topY_) * world_.fx->rnd(0.f, 1.f)}, 1, sf::Color(140, 200, 255));
    wasActive_ = a;
}

void ElectricFence::draw(sf::RenderWindow& window) {
    sf::Sprite s = sprite;
    if (active()) {
        int f = 1 + static_cast<int>(world_.time * 18.f) % 2;
        for (float y = topY_; y < base_.y - 20.f; y += 32.f) {
            s.setTextureRect(sf::IntRect({f * 32, 0}, {32, 32}));
            s.setPosition({base_.x - 16.f, y});
            window.draw(s);
        }
    }
    // emitter on the floor and the mirror cap on the ceiling
    s.setTextureRect(sf::IntRect({0, 0}, {32, 32}));
    s.setPosition({base_.x - 16.f, base_.y - 32.f});
    window.draw(s);
    s.setScale({1.f, -1.f});
    s.setPosition({base_.x - 16.f, topY_ + 32.f});
    window.draw(s);
}

std::vector<sf::FloatRect> ElectricFence::hazardBoxes() const {
    if (!active()) return {};
    return {{{base_.x - 7.f, topY_}, {14.f, base_.y - topY_ - 12.f}}};
}
