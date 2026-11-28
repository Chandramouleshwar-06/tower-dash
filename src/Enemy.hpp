// Enemy.hpp - every hazard that can kill the player on contact.
//
// All timed hazards read World::time with their own period + offset, so level
// files can line several of them up into combined patterns (waves, crossfire).
#pragma once

#include "Entity.hpp"
#include "Level.hpp"
#include "World.hpp"

#include <vector>

class Assets;

class Enemy : public Entity {
public:
    Enemy(const sf::Texture& tex, World& world, const EntitySpec& spec);

    // Lethal areas right now (empty when harmless).
    virtual std::vector<sf::FloatRect> hazardBoxes() const = 0;
    bool hits(const sf::FloatRect& box) const;

    // F1 debug overlay: red boxes over the lethal areas.
    virtual void drawDebug(sf::RenderWindow& window) const;
    virtual void onPlayerRespawn() {}

    char kind() const { return spec_.ch; }

protected:
    float phase() const;  // 0..period, offset applied

    World& world_;
    EntitySpec spec_;
    float period_ = 2.f, offset_ = 0.f, on_ = 1.f;
};

// Static floor spikes (48x24 sprite centred on its tile).
class Spikes : public Enemy {
public:
    Spikes(const Assets& a, World& w, const EntitySpec& s);
    void update(float) override {}
    std::vector<sf::FloatRect> hazardBoxes() const override;
};

// Ground robot patrolling between two columns.
class PatrolBot : public Enemy {
public:
    PatrolBot(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;

private:
    sf::Vector2f pos_;  // bottom-centre
    float minX_, maxX_, speed_;
    int dir_ = 1;
    float anim_ = 0.f;
};

// Hovering drone that telegraphs then swoops at the player.
class Drone : public Enemy {
public:
    Drone(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;
    void onPlayerRespawn() override;

private:
    enum class State { Hover, Warn, Swoop, Return } state_ = State::Hover;
    sf::Vector2f home_, pos_, target_;
    float timer_ = 0.f, cooldown_ = 0.f;
};

// Wall turret firing bolts horizontally on a fixed rhythm.
class Turret : public Enemy {
public:
    Turret(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;

private:
    struct Bolt {
        sf::Vector2f pos;
        float vx;
        float travelled = 0.f;
    };
    float range_ = 16.f * TILE;  // bolts fizzle after this distance
    const sf::Texture& boltTex_;
    std::vector<Bolt> bolts_;
    int dir_ = 1;
    sf::Vector2f muzzle_;
    float lastPhase_ = 0.f, flash_ = 0.f;
};

// Floor vent: idle -> warning puffs -> lethal steam column.
// Boss vents (boss=1) stay dormant until the boss triggers them.
class SteamVent : public Enemy {
public:
    SteamVent(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;
    void trigger(float delay);  // boss control
    bool isBossVent() const { return boss_; }

private:
    int state() const;  // 0 idle, 1 warning, 2 blasting
    bool boss_ = false;
    float bossTimer_ = -1000.f;  // dormant
    int lastState_ = 0;
    sf::Vector2f base_;
};

// Ceiling piston that slams down to the floor below.
class Crusher : public Enemy {
public:
    Crusher(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;

private:
    sf::Vector2f mount_;
    float travel_ = 160.f, extend_ = 0.f;
    bool lethal_ = false;
    bool slammed_ = false;
    float shakeX_ = 0.f;
};

// Floor-to-ceiling electric beam switching on and off.
class ElectricFence : public Enemy {
public:
    ElectricFence(const Assets& a, World& w, const EntitySpec& s);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    std::vector<sf::FloatRect> hazardBoxes() const override;

private:
    bool active() const;
    sf::Vector2f base_;
    float topY_ = 0.f;
    bool wasActive_ = false;
};
