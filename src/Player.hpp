// Player.hpp - the SteamMan. Platformer physics, ladders, dash, wall-jump,
// animation and death. Inherits the sprite + velocity from Entity.
#pragma once

#include "Entity.hpp"
#include "World.hpp"

#include <deque>

class Assets;
struct LadderZone;

class Player : public Entity {
public:
    // ---- tuning (values from the design spec) ----
    static constexpr float kGravity = 980.f;
    static constexpr float kJumpStrength = -650.f;
    static constexpr float kMoveSpeed = 180.f;
    static constexpr float kClimbSpeed = 130.f;
    static constexpr float kScale = 1.5f;
    static constexpr float kFeetOffset = 34.f;     // sprite centre -> feet
    static constexpr float kOneWayTolerance = 25.f;
    static constexpr float kHalfWidth = 14.f;      // hitbox 28 x 60
    static constexpr float kHeight = 60.f;
    static constexpr float kMaxFall = 900.f;
    static constexpr float kDashSpeed = 450.f;
    static constexpr float kDashTime = 0.18f;
    static constexpr float kDashCooldown = 0.6f;
    static constexpr float kCoyoteTime = 0.10f;
    static constexpr float kJumpBuffer = 0.12f;
    static constexpr float kWallSlideSpeed = 110.f;
    static constexpr float kWallJumpVy = -600.f;
    static constexpr float kWallJumpVx = 260.f;
    static constexpr float kConveyorSpeed = 70.f;

    Player(const Assets& assets, World& world);

    void setInput(const Input& in) { input_ = in; }
    void update(float dt) override;
    void draw(sf::RenderWindow& window) override;
    sf::FloatRect getBounds() const override;  // tight hitbox above the feet

    void spawnAt(sf::Vector2f feet);
    void kill();
    void knockback(float dir);  // used when you hit a boss weak spot

    bool isDead() const { return dead_; }
    bool deathFinished() const { return dead_ && deathTimer_ > 0.75f; }
    bool isDashing() const { return dashing_; }
    bool isClimbing() const { return isClimbing_; }
    bool isGrounded() const { return grounded_; }
    float dashReady01() const { return 1.f - dashCooldown_ / kDashCooldown; }
    const LadderZone* climbingLadder() const { return isClimbing_ ? ladder_ : nullptr; }
    sf::Vector2f getPosition() const { return pos_; }
    sf::Vector2f feet() const { return {pos_.x, pos_.y + kFeetOffset}; }
    sf::Vector2f center() const { return {pos_.x, pos_.y + kFeetOffset - kHeight / 2.f}; }
    int facing() const { return facing_; }
    const char* stateName() const;

    bool hasDash = false;
    bool hasWallJump = false;

private:
    enum class Anim { Idle, Run, Jump, Climb, Dash, Wall, Death };

    void step(float dt, bool firstStep);
    void moveX(float dx);
    void moveY(float dy);
    bool touchingWall(int dir) const;
    void updateAnimation(float dt);
    const sf::Texture& textureFor(Anim a) const;
    int frameCount(Anim a) const;

    const Assets& assets_;
    World& world_;
    Input input_;

    sf::Vector2f pos_{100.f, 100.f};  // sprite centre (origin {24,24})

    // state flags
    bool grounded_ = false, wasGrounded_ = false;
    bool isJumping = false;
    bool isClimbing_ = false;
    bool dashing_ = false;
    bool wallSliding_ = false;
    bool dead_ = false;
    bool peakedThisStep_ = false;

    float coyote_ = 0.f, jumpBuffer_ = 0.f;
    float dashTime_ = 0.f, dashCooldown_ = 0.f;
    bool airDashAvailable_ = true;
    float wallCoyote_ = 0.f;
    int wallDir_ = 0;
    float lockTime_ = 0.f, lockVx_ = 0.f;  // brief horizontal lock after wall-jump / knockback
    float deathTimer_ = 0.f;
    float jumpStartTimer_ = 0.f;
    float fallSpeedAtLanding_ = 0.f;
    float runDustTimer_ = 0.f;
    int ridingPlatform_ = -1;
    int facing_ = 1;
    LadderZone* ladder_ = nullptr;

    Anim anim_ = Anim::Idle;
    int frame_ = 0;
    float animTimer_ = 0.f;

    std::deque<sf::Vector2f> trail_;  // dash after-images
};
