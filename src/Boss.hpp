// Boss.hpp - the three tower bosses.
//   SteamGolem      : stomp shockwaves + vent volleys; dash into its exposed core.
//   FurnaceGuardian : molten-metal floods + fireballs; pull the 3 levers.
//   DrillChase      : a giant drill (the rising flood) chases you up a shaft while
//                     debris rains down; reach the exit to win.
#pragma once

#include "World.hpp"

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <string>
#include <vector>

class Assets;
class Player;
class SteamVent;

class Boss {
public:
    explicit Boss(World& w) : world_(w) {}
    virtual ~Boss() = default;

    virtual void update(float dt) = 0;
    virtual void draw(sf::RenderWindow& window) = 0;
    virtual bool hitsPlayer(const sf::FloatRect& box) const = 0;
    // Player touches a weak spot / lever. Returns true when the boss took damage.
    virtual bool interact(Player&) { return false; }
    virtual std::vector<sf::FloatRect> debugBoxes() const { return {}; }
    virtual void onPlayerRespawn() {}
    virtual std::string title() const = 0;
    virtual bool showHealth() const { return true; }
    virtual void drawOverlay(sf::RenderWindow&) {}  // drawn after the player (floods etc.)

    int hp() const { return hp_; }
    int maxHp() const { return maxHp_; }
    bool defeated() const { return defeated_; }

protected:
    World& world_;
    int hp_ = 3, maxHp_ = 3;
    bool defeated_ = false;
};

// --------------------------------------------------------------------------- //
class SteamGolem : public Boss {
public:
    SteamGolem(World& w, const Assets& a, sf::Vector2f anchorBottomCentre, std::vector<SteamVent*> vents);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    bool hitsPlayer(const sf::FloatRect& box) const override;
    bool interact(Player& p) override;
    std::vector<sf::FloatRect> debugBoxes() const override;
    void onPlayerRespawn() override;
    std::string title() const override { return "STEAM GOLEM"; }

private:
    enum class State { Idle, Windup, Slam, Volley, Exposed, Hurt, Dying, Dead };
    sf::FloatRect bodyBox() const;
    sf::FloatRect coreBox() const;
    int phaseNo() const { return maxHp_ - hp_ + 1; }

    sf::Sprite sprite_, wave_;
    sf::Vector2f anchor_;
    std::vector<SteamVent*> vents_;
    State state_ = State::Idle;
    float timer_ = 1.5f;
    int stompsLeft_ = 1;
    struct Wave {
        float x, speed;
    };
    std::vector<Wave> waves_;
};

// --------------------------------------------------------------------------- //
class FurnaceGuardian : public Boss {
public:
    FurnaceGuardian(World& w, const Assets& a, sf::Vector2f topCentre, float floorY, std::vector<sf::Vector2f> levers);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    void drawOverlay(sf::RenderWindow& window) override;
    bool hitsPlayer(const sf::FloatRect& box) const override;
    bool interact(Player& p) override;
    std::vector<sf::FloatRect> debugBoxes() const override;
    void onPlayerRespawn() override;
    std::string title() const override { return "FURNACE GUARDIAN"; }

private:
    enum class State { Calm, Rise, Hold, Drain };
    int phaseNo() const { return std::min(3, maxHp_ - hp_ + 1); }

    const Assets& assets_;
    sf::Sprite sprite_, lever_, fireball_, flood_;
    sf::Vector2f top_;
    float floorY_, floodY_;
    State state_ = State::Calm;
    float timer_ = 5.f, shotTimer_ = 2.5f, hurt_ = 0.f;
    struct Lever {
        sf::Vector2f pos;
        bool pulled = false;
    };
    std::vector<Lever> levers_;
    struct Fireball {
        sf::Vector2f pos, vel;
        float life;
    };
    std::vector<Fireball> shots_;
};

// --------------------------------------------------------------------------- //
class DrillChase : public Boss {
public:
    DrillChase(World& w, const Assets& a, const float* floodY);
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    void drawOverlay(sf::RenderWindow& window) override;
    bool hitsPlayer(const sf::FloatRect& box) const override;
    std::vector<sf::FloatRect> debugBoxes() const override;
    void onPlayerRespawn() override { rocks_.clear(); spawnTimer_ = 1.5f; }
    std::string title() const override { return "THE DRILL"; }
    bool showHealth() const override { return false; }

private:
    const float* floodY_;
    sf::Sprite drill_, rock_;
    float spawnTimer_ = 2.f;
    struct Rock {
        sf::Vector2f pos;
        float vy, warn, spin;
        int variant;
    };
    std::vector<Rock> rocks_;
};
