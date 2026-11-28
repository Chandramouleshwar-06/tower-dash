// Level.hpp - tile map loaded from levels/*.txt plus all "terrain" behaviour:
// solid / one-way tiles, ladders, locked doors, crumbling floors, cracked walls,
// conveyors, molten metal, moving platforms. Rendering uses vertex arrays.
#pragma once

#include <SFML/Graphics.hpp>

#include <map>
#include <string>
#include <vector>

class Particles;

constexpr float TILE = 32.f;

// One entity character found in the map, with its merged parameters.
struct EntitySpec {
    char ch = '?';
    int col = 0, row = 0;
    std::map<std::string, std::string> params;

    float num(const std::string& key, float def) const;
    std::string str(const std::string& key, const std::string& def) const;
    bool has(const std::string& key) const { return params.count(key) != 0; }
    sf::Vector2f cellTopLeft() const { return {col * TILE, row * TILE}; }
    sf::Vector2f groundPos() const { return {(col + 0.5f) * TILE, (row + 1) * TILE}; }  // bottom-centre
};

// A climbable ladder (2 tiles wide). rect is the 60px wide climb hitbox.
struct LadderZone {
    sf::FloatRect rect;
    char kind = 'H';      // H normal, h breaking, Z electrified
    int col = 0, rowTop = 0, rowBottom = 0, width = 2;
    float topY = 0.f;     // y of the upper floor surface (top of the ladder)
    float centerX = 0.f;
    // breaking ladders
    float integrity = 2.4f, maxIntegrity = 2.4f, brokenTimer = 0.f;
    bool broken = false;
    // electrified ladders
    float period = 3.f, offset = 0.f, on = 1.2f;
    bool electrified(float time) const;
};

struct DoorRun {
    char ch = 'R';        // R red, U blue, Y yellow
    int col = 0, r0 = 0, r1 = 0;
    bool open = false;
    sf::FloatRect rect() const { return {{col * TILE, r0 * TILE}, {TILE, (r1 - r0 + 1) * TILE}}; }
};

struct Platform {
    sf::Vector2f start, pos, delta;
    float range = 128.f, speed = 60.f, offset = 0.f;
    bool vertical = false;
    sf::FloatRect rect() const { return {pos, {96.f, 16.f}}; }
};

class Level {
public:
    bool load(const std::string& path, std::string& err);

    // ---- header data ----
    std::string name, theme = "factory", music = "factory", kind = "tower", next = "end", stem;
    float medals[4] = {0, 0, 0, 0};  // gold silver bronze dev (seconds)
    bool hasFlood = false;
    float floodSpeed = 0.f, floodDelay = 0.f;

    int W = 0, H = 0;
    float widthPx() const { return W * TILE; }
    float heightPx() const { return H * TILE; }

    std::vector<EntitySpec> entities;
    std::vector<LadderZone> ladders;
    std::vector<DoorRun> doors;
    std::vector<Platform> platforms;

    // ---- tile queries ----
    char at(int c, int r) const;
    bool solid(int c, int r) const;
    bool oneWay(int c, int r) const;
    bool isLadderCell(int c, int r) const;
    int conveyorAt(int c, int r) const;  // -1 left, +1 right, 0 none
    bool solidAtPoint(sf::Vector2f p) const { return solid(cellOf(p.x), cellOf(p.y)); }
    bool lineClear(sf::Vector2f a, sf::Vector2f b) const;  // no solid tile between a and b
    static int cellOf(float v);

    // ---- interactions ----
    bool breakCracked(int c, int r, Particles& fx);  // removes a vertical run of '%'
    DoorRun* doorAt(int c, int r);
    void openDoor(DoorRun& d, Particles& fx);
    void touchCrumble(int c, int r);
    LadderZone* ladderAt(const sf::FloatRect& box);
    std::vector<sf::FloatRect> moltenRects() const;

    void update(float dt, float time);
    void resetDynamic();  // restore crumbles + broken ladders (called on respawn)

    // ---- rendering ----
    void drawBackground(sf::RenderTarget& t, const sf::Texture& tileset);
    void drawForeground(sf::RenderTarget& t, const sf::Texture& tileset, float time);

private:
    struct Crumble {
        int c = 0, r = 0;
        int state = 0;  // 0 intact, 1 shaking, 2 gone
        float timer = 0.f;
    };

    std::vector<std::string> grid_;
    std::vector<int> bgTile_;
    std::vector<int> ladderIdx_;
    std::vector<Crumble> crumbles_;
    std::vector<std::pair<int, int>> animCells_;  // conveyors, molten
    sf::VertexArray bgVA_, fgVA_, animVA_;
    bool dirty_ = true;

    bool inBounds(int c, int r) const { return c >= 0 && c < W && r >= 0 && r < H; }
    void computeBackground();
    void buildLadders(const std::map<char, std::map<std::string, std::string>>& defaults);
    void buildDoors();
    void rebuildStatic();
    int crumbleIndex(int c, int r) const;
};

// Append a 32x32 tile quad (two triangles) to a vertex array.
void appendTile(sf::VertexArray& va, sf::Vector2f pos, int tileId, bool flipX = false,
                sf::Color color = sf::Color::White, sf::Vector2f size = {TILE, TILE});
