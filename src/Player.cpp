// Player.cpp - SteamMan movement, collision and animation.
#include "Player.hpp"

#include "Assets.hpp"
#include "Audio.hpp"
#include "Level.hpp"
#include "Particles.hpp"

#include <algorithm>
#include <cmath>

Player::Player(const Assets& assets, World& world)
    : Entity(assets.tex("SteamMan_idle")), assets_(assets), world_(world) {
    sprite.setTextureRect(sf::IntRect({0, 0}, {48, 48}));
    sprite.setOrigin({24.f, 24.f});
    sprite.setScale({kScale, kScale});
}

sf::FloatRect Player::getBounds() const {
    float feetY = pos_.y + kFeetOffset;
    return {{pos_.x - kHalfWidth, feetY - kHeight}, {kHalfWidth * 2.f, kHeight}};
}

void Player::spawnAt(sf::Vector2f feetPos) {
    pos_ = {feetPos.x, feetPos.y - kFeetOffset};
    velocity = {0.f, 0.f};
    grounded_ = wasGrounded_ = true;
    isJumping = isClimbing_ = dashing_ = wallSliding_ = dead_ = false;
    coyote_ = jumpBuffer_ = dashTime_ = dashCooldown_ = wallCoyote_ = lockTime_ = 0.f;
    deathTimer_ = 0.f;
    airDashAvailable_ = true;
    ridingPlatform_ = -1;
    ladder_ = nullptr;
    trail_.clear();
    anim_ = Anim::Idle;
    frame_ = 0;
}

void Player::kill() {
    if (dead_) return;
    dead_ = true;
    deathTimer_ = 0.f;
    isClimbing_ = dashing_ = false;
    velocity = {0.f, 0.f};
    anim_ = Anim::Death;
    frame_ = 0;
    animTimer_ = 0.f;
    world_.fx->steam(center(), 22, 16.f);
    world_.fx->sparks(center(), 14, sf::Color(255, 220, 140));
    world_.audio->play("death");
    world_.shake = std::max(world_.shake, 9.f);
}

void Player::knockback(float dir) {
    dashing_ = false;
    lockTime_ = 0.28f;
    lockVx_ = dir * 340.f;
    velocity.y = -360.f;
    grounded_ = false;
}

const char* Player::stateName() const {
    if (dead_) return "DEAD";
    if (dashing_) return "DASH";
    if (isClimbing_) return "CLIMB";
    if (wallSliding_) return "WALL";
    if (!grounded_) return isJumping ? "JUMP" : "FALL";
    return std::abs(velocity.x) > 1.f ? "RUN" : "IDLE";
}

// --------------------------------------------------------------------------- //
void Player::update(float dt) {
    if (dead_) {
        deathTimer_ += dt;
        updateAnimation(dt);
        return;
    }
    // Sub-step the physics so fast falls / dashes never tunnel through tiles.
    const float maxStep = 1.f / 120.f;
    int steps = std::max(1, static_cast<int>(std::ceil(dt / maxStep)));
    float h = dt / steps;
    for (int i = 0; i < steps && !dead_; ++i) step(h, i == 0);
    updateAnimation(dt);
}

void Player::step(float dt, bool firstStep) {
    Level& L = *world_.level;
    wasGrounded_ = grounded_;

    // ---- timers + edge-triggered input (consumed once per frame) ----
    if (firstStep && input_.jumpPressed) jumpBuffer_ = kJumpBuffer;
    jumpBuffer_ = std::max(0.f, jumpBuffer_ - dt);
    coyote_ = std::max(0.f, coyote_ - dt);
    wallCoyote_ = std::max(0.f, wallCoyote_ - dt);
    dashCooldown_ = std::max(0.f, dashCooldown_ - dt);
    lockTime_ = std::max(0.f, lockTime_ - dt);
    jumpStartTimer_ = std::max(0.f, jumpStartTimer_ - dt);

    // ---- ride moving platforms ----
    // (Level::update moved the platforms once this frame; carry the rider by the same delta.)
    if (firstStep && grounded_ && ridingPlatform_ >= 0 && ridingPlatform_ < static_cast<int>(L.platforms.size())) {
        const auto& p = L.platforms[ridingPlatform_];
        moveX(p.delta.x);
        pos_.y += p.delta.y;
    }

    int dir = (input_.right ? 1 : 0) - (input_.left ? 1 : 0);
    if (dir != 0 && !isClimbing_ && !dashing_ && lockTime_ <= 0.f) facing_ = dir;

    // ---- start a dash ----
    if (firstStep && input_.dashPressed && hasDash && !dashing_ && dashCooldown_ <= 0.f && airDashAvailable_ &&
        !isClimbing_) {
        dashing_ = true;
        dashTime_ = kDashTime;
        dashCooldown_ = kDashCooldown;
        if (!grounded_) airDashAvailable_ = false;
        if (dir != 0) facing_ = dir;
        velocity.y = 0.f;
        world_.audio->play("dash");
        world_.fx->steam(center() - sf::Vector2f(facing_ * 16.f, 0.f), 8, 6.f);
        trail_.clear();
    }

    // ---- ladders: grab ----
    if (!isClimbing_ && !dashing_) {
        LadderZone* z = L.ladderAt(getBounds());
        float feetY = pos_.y + kFeetOffset;
        if (z) {
            bool atTop = feetY <= z->topY + 2.f;
            if ((input_.up && !atTop) || (input_.down && feetY < z->rect.position.y + z->rect.size.y - 2.f)) {
                isClimbing_ = true;
                ladder_ = z;
                isJumping = false;
                velocity = {0.f, 0.f};
                ridingPlatform_ = -1;
            }
        }
    }

    peakedThisStep_ = false;
    if (dashing_) {
        // ---- dash: fixed horizontal burst, no gravity ----
        dashTime_ -= dt;
        velocity.x = facing_ * kDashSpeed;
        velocity.y = 0.f;
        trail_.push_back(pos_);
        if (trail_.size() > 6) trail_.pop_front();
        if (dashTime_ <= 0.f) {
            dashing_ = false;
            velocity.x = facing_ * kMoveSpeed;
        }
    } else if (isClimbing_) {
        // ---- climbing: gravity off, vertical only ----
        if (!ladder_ || ladder_->broken) {
            isClimbing_ = false;
        } else {
            pos_.x += (ladder_->centerX - pos_.x) * std::min(1.f, dt * 18.f);
            velocity.x = 0.f;
            velocity.y = input_.up ? -kClimbSpeed : (input_.down ? kClimbSpeed : 0.f);
            if (ladder_->kind == 'h' && velocity.y != 0.f) {
                ladder_->integrity -= dt;
                if (ladder_->integrity <= 0.f) {
                    ladder_->broken = true;
                    ladder_->brokenTimer = 4.f;
                    isClimbing_ = false;
                    world_.audio->play("break");
                    world_.fx->rubble(center(), 14, sf::Color(130, 90, 50));
                }
            }
            if (firstStep && input_.jumpPressed) {  // jump off the ladder
                isClimbing_ = false;
                velocity.y = -420.f;
                velocity.x = dir * kMoveSpeed;
                jumpBuffer_ = 0.f;
                isJumping = true;
            } else if (dir != 0 && grounded_) {  // step off sideways at the bottom
                isClimbing_ = false;
            }
        }
    } else {
        // ---- normal platforming ----
        float target = dir * kMoveSpeed;
        if (grounded_) {
            float fy = pos_.y + kFeetOffset + 2.f;
            int conv = L.conveyorAt(Level::cellOf(pos_.x), Level::cellOf(fy));
            target += conv * kConveyorSpeed;
        }
        velocity.x = lockTime_ > 0.f ? lockVx_ : target;

        float prevVy = velocity.y;
        velocity.y = std::min(velocity.y + kGravity * dt, kMaxFall);
        if (prevVy < 0.f && velocity.y >= 0.f) peakedThisStep_ = true;

        // wall slide
        wallSliding_ = false;
        if (!grounded_ && hasWallJump && dir != 0 && touchingWall(dir) && velocity.y > 0.f) {
            wallSliding_ = true;
            wallDir_ = dir;
            wallCoyote_ = kCoyoteTime;
            velocity.y = std::min(velocity.y, kWallSlideSpeed);
            airDashAvailable_ = true;
        }

        // jump / wall jump
        if (jumpBuffer_ > 0.f) {
            if (grounded_ || coyote_ > 0.f) {
                velocity.y = kJumpStrength;
                isJumping = true;
                grounded_ = false;
                coyote_ = 0.f;
                jumpBuffer_ = 0.f;
                jumpStartTimer_ = 0.08f;
                ridingPlatform_ = -1;
                world_.audio->play("jump", 0.8f);
                world_.fx->dust(feet(), 5);
            } else if (hasWallJump && (wallSliding_ || wallCoyote_ > 0.f)) {
                velocity.y = kWallJumpVy;
                lockTime_ = 0.16f;
                lockVx_ = -wallDir_ * kWallJumpVx;
                facing_ = -wallDir_;
                isJumping = true;
                wallSliding_ = false;
                wallCoyote_ = 0.f;
                jumpBuffer_ = 0.f;
                world_.audio->play("jump", 0.8f, 1.15f);
                world_.fx->dust({pos_.x + wallDir_ * kHalfWidth, pos_.y + 10.f}, 6);
            }
        }
        // variable jump height: releasing early cuts the rise
        if (isJumping && !input_.jumpHeld && velocity.y < -260.f && lockTime_ <= 0.f) velocity.y = -260.f;
    }

    // ---- integrate + collide ----
    float vyBefore = velocity.y;
    grounded_ = false;
    moveX(velocity.x * dt);
    moveY(velocity.y * dt);

    // clamp inside the map horizontally (spec: 30 .. width-30)
    pos_.x = std::clamp(pos_.x, 30.f, L.widthPx() - 30.f);

    if (isClimbing_ && ladder_) {
        float feetY = pos_.y + kFeetOffset;
        if (feetY <= ladder_->topY && velocity.y < 0.f) {  // climbed out the top
            pos_.y = ladder_->topY - kFeetOffset;
            isClimbing_ = false;
            grounded_ = true;
        } else if (grounded_ && vyBefore > 0.f) {          // reached the bottom
            isClimbing_ = false;
        } else if (!L.ladderAt(getBounds())) {
            isClimbing_ = false;
        }
    }

    if (grounded_) {
        coyote_ = kCoyoteTime;
        airDashAvailable_ = true;
        isJumping = false;
        wallSliding_ = false;
        if (!wasGrounded_ && !isClimbing_) {
            fallSpeedAtLanding_ = vyBefore;
            if (vyBefore > 250.f) {
                world_.fx->dust(feet(), 10);
                world_.audio->play("land", 0.6f);
            }
        }
        // crumbling floor under the feet starts to give way
        float fy = pos_.y + kFeetOffset + 2.f;
        int r = Level::cellOf(fy);
        for (int c = Level::cellOf(pos_.x - kHalfWidth + 1.f); c <= Level::cellOf(pos_.x + kHalfWidth - 1.f); ++c)
            if (L.at(c, r) == 'x') L.touchCrumble(c, r);
        // running dust
        runDustTimer_ -= dt;
        if (std::abs(velocity.x) > 100.f && runDustTimer_ <= 0.f) {
            world_.fx->dust(feet(), 1);
            runDustTimer_ = 0.12f;
        }
    } else if (wasGrounded_ && !isJumping) {
        ridingPlatform_ = -1;
    }
}

bool Player::touchingWall(int dir) const {
    const Level& L = *world_.level;
    sf::FloatRect b = getBounds();
    float x = dir > 0 ? b.position.x + b.size.x + 1.f : b.position.x - 1.f;
    int c = Level::cellOf(x);
    for (float y = b.position.y + 4.f; y < b.position.y + b.size.y - 4.f; y += 16.f)
        if (L.solid(c, Level::cellOf(y))) return true;
    return false;
}

// Horizontal move with tile collision. Dashing smashes cracked walls; holding
// the right keycard opens locked doors.
void Player::moveX(float dx) {
    if (dx == 0.f) return;
    Level& L = *world_.level;
    pos_.x += dx;
    sf::FloatRect b = getBounds();
    int r0 = Level::cellOf(b.position.y + 0.5f);
    int r1 = Level::cellOf(b.position.y + b.size.y - 0.5f);
    int c = dx > 0 ? Level::cellOf(b.position.x + b.size.x - 0.001f) : Level::cellOf(b.position.x);
    for (int r = r0; r <= r1; ++r) {
        if (!L.solid(c, r)) continue;
        char ch = L.at(c, r);
        if (ch == '%' && dashing_) {
            L.breakCracked(c, r, *world_.fx);
            world_.audio->play("break");
            world_.shake = std::max(world_.shake, 6.f);
            continue;
        }
        if (ch == 'R' || ch == 'U' || ch == 'Y') {
            if (world_.keys[World::keyIndexForDoor(ch)]) {
                if (DoorRun* d = L.doorAt(c, r)) {
                    L.openDoor(*d, *world_.fx);
                    world_.audio->play("door");
                }
                continue;
            }
        }
        // blocked
        if (dx > 0) pos_.x = c * TILE - kHalfWidth - 0.01f;
        else pos_.x = (c + 1) * TILE + kHalfWidth + 0.01f;
        velocity.x = 0.f;
        if (dashing_) {
            dashing_ = false;
            world_.fx->sparks({pos_.x + facing_ * kHalfWidth, pos_.y + 10.f}, 6);
        }
        return;
    }
}

// Vertical move: solid tiles block both ways; one-way tiles (catwalks, ladder
// tops, crumbling floors, moving platforms) only catch you while falling.
void Player::moveY(float dy) {
    if (dy == 0.f) return;
    Level& L = *world_.level;
    float oldFeet = pos_.y + kFeetOffset;
    pos_.y += dy;
    float feetY = pos_.y + kFeetOffset;
    sf::FloatRect b = getBounds();
    int c0 = Level::cellOf(b.position.x + 0.5f);
    int c1 = Level::cellOf(b.position.x + b.size.x - 0.5f);

    if (dy > 0.f) {
        // Spec one-way rule: while falling (velocity.y > 0) the feet snap onto a
        // platform whose top lies within the tolerance band.
        int rStart = Level::cellOf(oldFeet - kOneWayTolerance);
        int rEnd = Level::cellOf(feetY);
        for (int r = std::max(0, rStart); r <= rEnd; ++r) {
            float top = r * TILE;
            if (feetY < top) continue;
            bool crossed = oldFeet <= top + 1.f;
            bool peakAssist = peakedThisStep_ && feetY - top <= kOneWayTolerance;
            for (int c = c0; c <= c1; ++c) {
                bool land = false;
                // ledge assist only for catwalks / crumbling floors - never ladder tops,
                // otherwise a jump under a ladder hole would skip the climb
                char ch = L.at(c, r);
                bool assist = peakAssist && (ch == '-' || ch == 'x');
                if (L.solid(c, r) && (crossed || feetY - top <= kOneWayTolerance * 0.5f)) land = true;
                else if (!isClimbing_ && L.oneWay(c, r) && (crossed || assist)) land = true;
                if (land) {
                    pos_.y = top - kFeetOffset;
                    velocity.y = 0.f;
                    grounded_ = true;
                    ridingPlatform_ = -1;
                    return;
                }
            }
        }
        // moving platforms
        if (!isClimbing_) {
            for (size_t i = 0; i < L.platforms.size(); ++i) {
                sf::FloatRect pr = L.platforms[i].rect();
                float top = pr.position.y;
                if (b.position.x + b.size.x <= pr.position.x || b.position.x >= pr.position.x + pr.size.x) continue;
                if (oldFeet <= top + 2.f + std::abs(L.platforms[i].delta.y) && feetY >= top) {
                    pos_.y = top - kFeetOffset;
                    velocity.y = 0.f;
                    grounded_ = true;
                    ridingPlatform_ = static_cast<int>(i);
                    return;
                }
            }
        }
    } else {
        int r = Level::cellOf(b.position.y);
        for (int c = c0; c <= c1; ++c) {
            if (L.solid(c, r) || L.at(c, r) == '*') {  // molten pools in a beam act as its ceiling
                pos_.y = (r + 1) * TILE + kHeight - kFeetOffset + 0.01f;
                velocity.y = 0.f;
                return;
            }
        }
    }
}

// --------------------------------------------------------------------------- //
const sf::Texture& Player::textureFor(Anim a) const {
    switch (a) {
        case Anim::Run: return assets_.tex("SteamMan_run");
        case Anim::Jump: return assets_.tex("SteamMan_jump");
        case Anim::Climb: return assets_.tex("SteamMan_climb");
        case Anim::Dash: return assets_.tex("SteamMan_dash");
        case Anim::Wall: return assets_.tex("SteamMan_wall");
        case Anim::Death: return assets_.tex("SteamMan_death");
        default: return assets_.tex("SteamMan_idle");
    }
}

int Player::frameCount(Anim a) const {
    switch (a) {
        case Anim::Run: return 6;
        case Anim::Dash:
        case Anim::Wall: return 2;
        default: return 4;
    }
}

void Player::updateAnimation(float dt) {
    Anim want;
    if (dead_) want = Anim::Death;
    else if (dashing_) want = Anim::Dash;
    else if (isClimbing_) want = Anim::Climb;
    else if (wallSliding_) want = Anim::Wall;
    else if (!grounded_) want = Anim::Jump;
    else if (std::abs(velocity.x) > 10.f) want = Anim::Run;
    else want = Anim::Idle;

    if (want != anim_) {
        anim_ = want;
        frame_ = 0;
        animTimer_ = 0.f;
    }

    float frameTime = 0.2f;
    switch (anim_) {
        case Anim::Idle: frameTime = 0.24f; break;
        case Anim::Run: frameTime = 0.085f; break;
        case Anim::Climb: frameTime = 0.13f; break;
        case Anim::Dash: frameTime = 0.06f; break;
        case Anim::Wall: frameTime = 0.2f; break;
        case Anim::Death: frameTime = 0.13f; break;
        default: break;
    }

    if (anim_ == Anim::Jump) {
        // pick the jump pose from vertical speed: launch, rise, apex, fall/landing
        if (jumpStartTimer_ > 0.f) frame_ = 0;
        else if (velocity.y < -150.f) frame_ = 1;
        else if (velocity.y < 150.f) frame_ = 2;
        else frame_ = 3;
    } else {
        bool advance = !(anim_ == Anim::Climb && velocity.y == 0.f);
        if (advance) animTimer_ += dt;
        while (animTimer_ >= frameTime) {
            animTimer_ -= frameTime;
            if (anim_ == Anim::Death) frame_ = std::min(frame_ + 1, 3);
            else frame_ = (frame_ + 1) % frameCount(anim_);
        }
    }

    sprite.setTexture(textureFor(anim_));
    sprite.setTextureRect(sf::IntRect({frame_ * 48, 0}, {48, 48}));
    int dirSign = (anim_ == Anim::Wall) ? wallDir_ : facing_;
    if (anim_ == Anim::Climb) dirSign = 1;
    sprite.setScale({kScale * static_cast<float>(dirSign == 0 ? 1 : dirSign), kScale});
    sprite.setPosition(pos_);
}

void Player::draw(sf::RenderWindow& window) {
    // dash after-images
    if (dashing_) {
        int i = 0;
        for (const auto& p : trail_) {
            sf::Sprite ghost = sprite;
            ghost.setPosition(p);
            ghost.setColor(sf::Color(120, 230, 255, static_cast<std::uint8_t>(30 + i * 18)));
            window.draw(ghost);
            ++i;
        }
    }
    // flash while the dash is recharging? keep the body readable instead.
    window.draw(sprite);
}
