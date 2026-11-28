// Level.cpp - parsing, tile queries, terrain behaviour and tile rendering.
#include "Level.hpp"

#include "Particles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>

namespace {

const std::string kEntityChars = "SPEorbyAGQKM^BDTVCFI";

bool isPermanentSolid(char ch) { return ch == '#' || ch == '=' || ch == '<' || ch == '>'; }
bool isLadderChar(char ch) { return ch == 'H' || ch == 'h' || ch == 'Z'; }

// cheap deterministic per-cell hash for background variety
unsigned cellHash(int c, int r) {
    unsigned h = static_cast<unsigned>(c) * 73856093u ^ static_cast<unsigned>(r) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

std::map<std::string, std::string> parseKeyValues(std::istringstream& in) {
    std::map<std::string, std::string> out;
    std::string tok;
    while (in >> tok) {
        auto eq = tok.find('=');
        if (eq != std::string::npos) out[tok.substr(0, eq)] = tok.substr(eq + 1);
    }
    return out;
}

}  // namespace

// --------------------------------------------------------------------------- //
float EntitySpec::num(const std::string& key, float def) const {
    auto it = params.find(key);
    if (it == params.end()) return def;
    try {
        return std::stof(it->second);
    } catch (...) {
        return def;
    }
}

std::string EntitySpec::str(const std::string& key, const std::string& def) const {
    auto it = params.find(key);
    return it == params.end() ? def : it->second;
}

bool LadderZone::electrified(float time) const {
    if (kind != 'Z') return false;
    float ph = std::fmod(time + offset, period);
    if (ph < 0) ph += period;
    return ph < on;
}

int Level::cellOf(float v) { return static_cast<int>(std::floor(v / TILE)); }

// --------------------------------------------------------------------------- //
bool Level::load(const std::string& path, std::string& err) {
    std::ifstream in(path);
    if (!in) {
        err = "cannot open " + path;
        return false;
    }
    // stem = file name without folder / extension
    stem = path;
    if (auto s = stem.find_last_of("/\\"); s != std::string::npos) stem = stem.substr(s + 1);
    if (auto d = stem.find('.'); d != std::string::npos) stem = stem.substr(0, d);

    std::map<char, std::map<std::string, std::string>> defaults;
    std::map<std::pair<int, int>, std::map<std::string, std::string>> perCell;
    grid_.clear();

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '@') {
            std::istringstream ss(line);
            std::string key;
            ss >> key;
            if (key == "@name") {
                std::getline(ss, name);
                if (!name.empty() && name[0] == ' ') name.erase(0, 1);
            } else if (key == "@theme") ss >> theme;
            else if (key == "@music") ss >> music;
            else if (key == "@kind") ss >> kind;
            else if (key == "@next") ss >> next;
            else if (key == "@medals") ss >> medals[0] >> medals[1] >> medals[2] >> medals[3];
            else if (key == "@flood") {
                ss >> floodSpeed >> floodDelay;
                hasFlood = floodSpeed > 0.f;
            } else if (key == "@set") {
                std::string ch;
                ss >> ch;
                if (!ch.empty()) {
                    auto kv = parseKeyValues(ss);
                    for (auto& [k, v] : kv) defaults[ch[0]][k] = v;
                }
            } else if (key == "@at") {
                std::string pos;
                ss >> pos;
                auto comma = pos.find(',');
                if (comma != std::string::npos) {
                    int c = std::stoi(pos.substr(0, comma)), r = std::stoi(pos.substr(comma + 1));
                    perCell[{c, r}] = parseKeyValues(ss);
                }
            }
            continue;
        }
        grid_.push_back(line);
    }
    if (grid_.empty()) {
        err = path + ": no map rows";
        return false;
    }
    H = static_cast<int>(grid_.size());
    W = static_cast<int>(grid_[0].size());
    for (auto& row : grid_) {
        if (static_cast<int>(row.size()) != W) {
            err = path + ": rows have different widths";
            return false;
        }
    }

    // Pull entities out of the grid.
    entities.clear();
    platforms.clear();
    for (int r = 0; r < H; ++r) {
        for (int c = 0; c < W; ++c) {
            char ch = grid_[r][c];
            if (kEntityChars.find(ch) == std::string::npos) continue;
            EntitySpec e;
            e.ch = ch;
            e.col = c;
            e.row = r;
            if (defaults.count(ch)) e.params = defaults[ch];
            if (perCell.count({c, r}))
                for (auto& [k, v] : perCell[{c, r}]) e.params[k] = v;
            grid_[r][c] = '.';
            if (ch == 'M') {
                Platform p;
                p.start = p.pos = {c * TILE, r * TILE};
                p.range = e.num("range", 4) * TILE;
                p.speed = e.num("speed", 60);
                p.offset = e.num("offset", 0);
                p.vertical = e.str("axis", "h") == "v";
                platforms.push_back(p);
            } else {
                entities.push_back(e);
            }
        }
    }

    // Crumbling floor cells + animated cells
    crumbles_.clear();
    animCells_.clear();
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) {
            char ch = grid_[r][c];
            if (ch == 'x') crumbles_.push_back({c, r, 0, 0.f});
            if (ch == '<' || ch == '>' || ch == '*') animCells_.push_back({c, r});
        }

    buildLadders(defaults);
    buildDoors();
    computeBackground();
    dirty_ = true;
    return true;
}

void Level::buildLadders(const std::map<char, std::map<std::string, std::string>>& defaults) {
    ladders.clear();
    ladderIdx_.assign(W * H, -1);
    for (int c = 0; c < W; ++c) {
        int r = 0;
        while (r < H) {
            char ch = grid_[r][c];
            if (!isLadderChar(ch)) {
                ++r;
                continue;
            }
            int r0 = r;
            while (r < H && grid_[r][c] == ch) ++r;
            int r1 = r - 1;
            if (c > 0 && grid_[r0][c - 1] == ch && ladderIdx_[r0 * W + c - 1] >= 0) {
                int idx = ladderIdx_[r0 * W + c - 1];
                ladders[idx].width++;
                for (int k = r0; k <= r1; ++k) ladderIdx_[k * W + c] = idx;
                continue;
            }
            LadderZone z;
            z.kind = ch;
            z.col = c;
            z.width = 1;  // grows as adjacent ladder columns merge in
            z.rowTop = r0;
            z.rowBottom = r1;
            z.topY = r0 * TILE;
            auto it = defaults.find(ch);
            if (it != defaults.end()) {
                EntitySpec tmp;
                tmp.params = it->second;
                z.period = tmp.num("period", z.period);
                z.on = tmp.num("on", z.on);
                z.offset = tmp.num("offset", z.offset);
            }
            z.offset += c * 0.37f;  // stagger electrified ladders naturally
            int idx = static_cast<int>(ladders.size());
            ladders.push_back(z);
            for (int k = r0; k <= r1; ++k) ladderIdx_[k * W + c] = idx;
        }
    }
    // final rects: 60px wide climb zone centred on the painted ladder (spec),
    // extended 8px above the top so you can grab it from the upper floor.
    for (auto& z : ladders) {
        float paintedW = z.width * TILE;
        z.centerX = z.col * TILE + paintedW / 2.f;
        z.rect = {{z.centerX - 30.f, z.topY - 8.f}, {60.f, (z.rowBottom - z.rowTop + 1) * TILE + 8.f}};
    }
}

void Level::buildDoors() {
    doors.clear();
    for (int c = 0; c < W; ++c) {
        int r = 0;
        while (r < H) {
            char ch = grid_[r][c];
            if (ch != 'R' && ch != 'U' && ch != 'Y') {
                ++r;
                continue;
            }
            int r0 = r;
            while (r < H && grid_[r][c] == ch) ++r;
            doors.push_back({ch, c, r0, r - 1, false});
        }
    }
}

// --------------------------------------------------------------------------- //
char Level::at(int c, int r) const {
    if (c < 0 || c >= W || r < 0) return '#';
    if (r >= H) return '.';
    return grid_[r][c];
}

bool Level::solid(int c, int r) const {
    char ch = at(c, r);
    return ch == '#' || ch == '=' || ch == '%' || ch == '<' || ch == '>' || ch == 'R' || ch == 'U' || ch == 'Y';
}

bool Level::isLadderCell(int c, int r) const {
    if (!inBounds(c, r)) return false;
    int idx = ladderIdx_[r * W + c];
    return idx >= 0 && !ladders[idx].broken;
}

bool Level::oneWay(int c, int r) const {
    char ch = at(c, r);
    if (ch == '-' || ch == 'x') return true;
    // top rung of a ladder is standable from above
    if (isLadderCell(c, r) && !isLadderCell(c, r - 1)) return true;
    return false;
}

int Level::conveyorAt(int c, int r) const {
    char ch = at(c, r);
    return ch == '>' ? 1 : (ch == '<' ? -1 : 0);
}

bool Level::lineClear(sf::Vector2f a, sf::Vector2f b) const {
    sf::Vector2f d = b - a;
    float len = std::hypot(d.x, d.y);
    int steps = std::max(1, static_cast<int>(len / 8.f));
    for (int i = 0; i <= steps; ++i)
        if (solidAtPoint(a + d * (static_cast<float>(i) / steps))) return false;
    return true;
}

std::vector<sf::FloatRect> Level::moltenRects() const {
    std::vector<sf::FloatRect> out;
    for (auto& [c, r] : animCells_)
        if (grid_[r][c] == '*') out.push_back({{c * TILE, r * TILE + 8.f}, {TILE, 14.f}});  // surface only
    return out;
}

// --------------------------------------------------------------------------- //
bool Level::breakCracked(int c, int r, Particles& fx) {
    if (at(c, r) != '%') return false;
    int r0 = r, r1 = r;
    while (r0 - 1 >= 0 && grid_[r0 - 1][c] == '%') --r0;
    while (r1 + 1 < H && grid_[r1 + 1][c] == '%') ++r1;
    for (int k = r0; k <= r1; ++k) {
        grid_[k][c] = '.';
        fx.rubble({(c + 0.5f) * TILE, (k + 0.5f) * TILE}, 10, sf::Color(120, 120, 120));
        fx.sparks({(c + 0.5f) * TILE, (k + 0.5f) * TILE}, 4);
    }
    dirty_ = true;
    return true;
}

DoorRun* Level::doorAt(int c, int r) {
    for (auto& d : doors)
        if (!d.open && d.col == c && r >= d.r0 && r <= d.r1) return &d;
    return nullptr;
}

void Level::openDoor(DoorRun& d, Particles& fx) {
    if (d.open) return;
    d.open = true;
    for (int k = d.r0; k <= d.r1; ++k) {
        grid_[k][d.col] = '.';
        fx.sparks({(d.col + 0.5f) * TILE, (k + 0.5f) * TILE}, 5, sf::Color(200, 230, 255));
    }
    dirty_ = true;
}

int Level::crumbleIndex(int c, int r) const {
    for (size_t i = 0; i < crumbles_.size(); ++i)
        if (crumbles_[i].c == c && crumbles_[i].r == r) return static_cast<int>(i);
    return -1;
}

void Level::touchCrumble(int c, int r) {
    int i = crumbleIndex(c, r);
    if (i >= 0 && crumbles_[i].state == 0) {
        crumbles_[i].state = 1;
        crumbles_[i].timer = 0.45f;
    }
}

LadderZone* Level::ladderAt(const sf::FloatRect& box) {
    float cx = box.position.x + box.size.x / 2.f;
    for (auto& z : ladders) {
        if (z.broken) continue;
        if (cx < z.rect.position.x || cx > z.rect.position.x + z.rect.size.x) continue;
        if (z.rect.findIntersection(box)) return &z;
    }
    return nullptr;
}

// --------------------------------------------------------------------------- //
void Level::update(float dt, float time) {
    for (auto& p : platforms) {
        float travel = std::max(1.f, p.range);
        float cycle = 2.f * travel / std::max(1.f, p.speed);
        float t = std::fmod(time + p.offset, cycle);
        float d = (t < cycle / 2.f) ? t * p.speed : (cycle - t) * p.speed;
        sf::Vector2f np = p.start + (p.vertical ? sf::Vector2f(0.f, -d) : sf::Vector2f(d, 0.f));
        p.delta = np - p.pos;
        p.pos = np;
    }
    for (auto& cr : crumbles_) {
        if (cr.state == 0) continue;
        cr.timer -= dt;
        if (cr.state == 1 && cr.timer <= 0.f) {
            cr.state = 2;
            cr.timer = 3.0f;
            grid_[cr.r][cr.c] = '.';
        } else if (cr.state == 2 && cr.timer <= 0.f) {
            cr.state = 0;
            grid_[cr.r][cr.c] = 'x';
        }
    }
    for (auto& z : ladders) {
        if (!z.broken) continue;
        z.brokenTimer -= dt;
        if (z.brokenTimer <= 0.f) {
            z.broken = false;
            z.integrity = z.maxIntegrity;
        }
    }
}

void Level::resetDynamic() {
    for (auto& cr : crumbles_) {
        cr.state = 0;
        cr.timer = 0.f;
        grid_[cr.r][cr.c] = 'x';
    }
    for (auto& z : ladders) {
        z.broken = false;
        z.integrity = z.maxIntegrity;
    }
}

// --------------------------------------------------------------------------- //
// Rendering
// --------------------------------------------------------------------------- //
void appendTile(sf::VertexArray& va, sf::Vector2f pos, int tileId, bool flipX, sf::Color color, sf::Vector2f size) {
    float tx = static_cast<float>((tileId % 8) * 32), ty = static_cast<float>((tileId / 8) * 32);
    float u0 = flipX ? tx + 32.f : tx, u1 = flipX ? tx : tx + 32.f;
    sf::Vector2f p0 = pos, p1 = pos + sf::Vector2f(size.x, 0), p2 = pos + size, p3 = pos + sf::Vector2f(0, size.y);
    sf::Vector2f t0{u0, ty}, t1{u1, ty}, t2{u1, ty + 32.f}, t3{u0, ty + 32.f};
    va.append({p0, color, t0});
    va.append({p1, color, t1});
    va.append({p2, color, t2});
    va.append({p0, color, t0});
    va.append({p2, color, t2});
    va.append({p3, color, t3});
}

void Level::computeBackground() {
    bgTile_.assign(W * H, -1);
    auto ceilingAbove = [&](int c, int r) { return isPermanentSolid(at(c, r - 1)); };
    // 2x2 windows two rows below each ceiling, every 9 columns where there is room
    for (int r = 1; r + 1 < H; ++r) {
        for (int c = 1; c + 1 < W - 1; ++c) {
            if (c % 9 != 4) continue;
            if (!isPermanentSolid(at(c, r - 2)) || !isPermanentSolid(at(c + 1, r - 2))) continue;
            if (at(c, r - 1) != '.' || at(c + 1, r - 1) != '.') continue;
            bool room = at(c, r) == '.' && at(c + 1, r) == '.' && at(c, r + 1) == '.' && at(c + 1, r + 1) == '.';
            if (!room) continue;
            bgTile_[r * W + c] = 24;
            bgTile_[r * W + c + 1] = 25;
            bgTile_[(r + 1) * W + c] = 32;
            bgTile_[(r + 1) * W + c + 1] = 33;
        }
    }
    for (int r = 0; r < H; ++r) {
        for (int c = 0; c < W; ++c) {
            char ch = at(c, r);
            if (isPermanentSolid(ch) || bgTile_[r * W + c] >= 0) continue;
            unsigned h = cellHash(c, r);
            int id;
            bool belowSolid = isPermanentSolid(at(c, r + 1));
            if (ceilingAbove(c, r) && c % 6 == 3) id = 3;                       // ceiling light
            else if (ceilingAbove(c, r) && (c / 5) % 4 == 1) id = 4;            // pipe run
            else if (belowSolid && ch == '.' && h % 11 == 0) id = 6;            // machine on floor
            else if (h % 23 == 0) id = 7;                                       // placard
            else if (h % 29 == 0) id = 26;                                      // glowing sign
            else if (h % 31 == 0) id = 5;                                       // vertical pipe
            else id = (h % 20 < 12) ? 0 : (h % 20 < 17 ? 1 : 2);
            bgTile_[r * W + c] = id;
        }
    }
}

void Level::rebuildStatic() {
    bgVA_.clear();
    fgVA_.clear();
    bgVA_.setPrimitiveType(sf::PrimitiveType::Triangles);
    fgVA_.setPrimitiveType(sf::PrimitiveType::Triangles);
    for (int r = 0; r < H; ++r) {
        for (int c = 0; c < W; ++c) {
            sf::Vector2f p{c * TILE, r * TILE};
            int bg = bgTile_[r * W + c];
            if (bg >= 0) appendTile(bgVA_, p, bg);
            char ch = grid_[r][c];
            switch (ch) {
                case '=': appendTile(fgVA_, p, at(c, r - 1) == '=' ? 9 : 8); break;
                case '#': appendTile(fgVA_, p, 10); break;
                case '%': appendTile(fgVA_, p, 18); break;
                case '-': appendTile(fgVA_, p, 11); break;
                case 'H':
                case 'Z': {
                    int base = ch == 'H' ? 12 : 16;
                    bool rightHalf = at(c - 1, r) == ch;
                    appendTile(fgVA_, p, base + (rightHalf ? 1 : 0));
                    break;
                }
                default: break;
            }
        }
    }
    dirty_ = false;
}

void Level::drawBackground(sf::RenderTarget& t, const sf::Texture& tileset) {
    if (dirty_) rebuildStatic();
    sf::RenderStates st;
    st.texture = &tileset;
    t.draw(bgVA_, st);
}

void Level::drawForeground(sf::RenderTarget& t, const sf::Texture& tileset, float time) {
    if (dirty_) rebuildStatic();
    sf::RenderStates st;
    st.texture = &tileset;
    t.draw(fgVA_, st);

    // animated / dynamic tiles rebuilt every frame (only a few hundred quads)
    animVA_.clear();
    animVA_.setPrimitiveType(sf::PrimitiveType::Triangles);
    int frame = static_cast<int>(time * 8.f) % 2;
    for (auto& [c, r] : animCells_) {
        char ch = grid_[r][c];
        sf::Vector2f p{c * TILE, r * TILE};
        if (ch == '>' || ch == '<') appendTile(animVA_, p, 20 + frame, ch == '<');
        else if (ch == '*') appendTile(animVA_, p, 22 + static_cast<int>(time * 3.f) % 2);
    }
    for (auto& cr : crumbles_) {
        if (cr.state == 2) continue;
        sf::Vector2f p{cr.c * TILE, cr.r * TILE};
        if (cr.state == 1) p.x += std::sin(time * 90.f + cr.c) * 2.f;
        appendTile(animVA_, p, 19, false, cr.state == 1 ? sf::Color(255, 200, 200) : sf::Color::White);
    }
    for (auto& z : ladders) {
        if (z.kind != 'h' || z.broken) continue;
        float wear = z.integrity / z.maxIntegrity;
        sf::Color tint(255, static_cast<std::uint8_t>(150 + 105 * wear), static_cast<std::uint8_t>(150 + 105 * wear));
        float jx = wear < 0.4f ? std::sin(time * 70.f) * 1.5f : 0.f;
        for (int r = z.rowTop; r <= z.rowBottom; ++r)
            for (int k = 0; k < z.width; ++k)
                appendTile(animVA_, {(z.col + k) * TILE + jx, r * TILE}, 14 + (k > 0 ? 1 : 0), false, tint);
    }
    t.draw(animVA_, st);
}
