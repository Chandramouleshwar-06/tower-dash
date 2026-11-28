// World.hpp - shared context handed to entities, plus the per-frame input snapshot.
#pragma once

#include <SFML/System/Vector2.hpp>

class Level;
class Player;
class Particles;
class Audio;
class Assets;

// Input sampled once per frame by Game.
struct Input {
    bool left = false, right = false, up = false, down = false;
    bool jumpHeld = false;
    bool jumpPressed = false;  // edge: pressed this frame
    bool dashPressed = false;  // edge: pressed this frame
};

// Everything a hazard / boss may need to look at. Owned by Game.
struct World {
    Level* level = nullptr;
    Player* player = nullptr;
    Particles* fx = nullptr;
    Audio* audio = nullptr;
    const Assets* assets = nullptr;
    float time = 0.f;   // seconds since the level started (drives every timed hazard)
    float shake = 0.f;  // camera shake intensity requested by gameplay
    sf::Vector2f camCenter{0.f, 0.f};
    bool keys[3] = {false, false, false};  // red, blue, yellow keycards held this run

    static int keyIndexForDoor(char door) { return door == 'R' ? 0 : (door == 'U' ? 1 : 2); }

    // Is a world position roughly on screen? (used to avoid off-screen sound spam)
    bool nearCamera(sf::Vector2f p, float margin = 200.f) const {
        return p.x > camCenter.x - 640.f - margin && p.x < camCenter.x + 640.f + margin &&
               p.y > camCenter.y - 360.f - margin && p.y < camCenter.y + 360.f + margin;
    }
};
