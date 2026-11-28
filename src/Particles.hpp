// Particles.hpp - tiny CPU particle system (dust, sparks, steam, debris bits).
// Every particle is a square drawn into one vertex array per frame.
#pragma once

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

class Particles {
public:
    struct P {
        sf::Vector2f pos, vel;
        float life = 0.f, maxLife = 1.f, size = 2.f, gravity = 0.f, drag = 0.f;
        sf::Color color;
        bool shrink = true;
    };

    float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng_); }

    void emit(sf::Vector2f pos, sf::Vector2f vel, float life, float size, sf::Color c,
              float gravity = 0.f, float drag = 0.f) {
        if (parts_.size() > 3000) return;
        P p;
        p.pos = pos;
        p.vel = vel;
        p.life = p.maxLife = life;
        p.size = size;
        p.color = c;
        p.gravity = gravity;
        p.drag = drag;
        parts_.push_back(p);
    }

    // Puff of dust when landing / running.
    void dust(sf::Vector2f at, int n = 8) {
        for (int i = 0; i < n; ++i)
            emit(at + sf::Vector2f(rnd(-10, 10), rnd(-3, 0)), {rnd(-60, 60), rnd(-50, -10)},
                 rnd(0.25f, 0.5f), rnd(2, 4), sf::Color(180, 170, 150, 200), 120.f, 2.f);
    }

    // Hot sparks (breaking walls, crushers, electricity).
    void sparks(sf::Vector2f at, int n, sf::Color c = sf::Color(255, 210, 90)) {
        for (int i = 0; i < n; ++i) {
            float a = rnd(0.f, 6.283f), s = rnd(60, 260);
            emit(at, {std::cos(a) * s, std::sin(a) * s - 60}, rnd(0.25f, 0.7f), rnd(1.5f, 3.f), c, 500.f, 1.f);
        }
    }

    // Rising steam.
    void steam(sf::Vector2f at, int n, float spread = 12.f) {
        for (int i = 0; i < n; ++i)
            emit(at + sf::Vector2f(rnd(-spread, spread), rnd(-4, 4)), {rnd(-20, 20), rnd(-120, -40)},
                 rnd(0.5f, 1.1f), rnd(3, 7), sf::Color(235, 240, 245, 170), -30.f, 1.5f);
    }

    // Chunky rubble.
    void rubble(sf::Vector2f at, int n, sf::Color c) {
        for (int i = 0; i < n; ++i)
            emit(at + sf::Vector2f(rnd(-14, 14), rnd(-14, 14)), {rnd(-200, 200), rnd(-300, -50)},
                 rnd(0.6f, 1.2f), rnd(3, 6), c, 900.f, 0.5f);
    }

    void update(float dt) {
        for (auto& p : parts_) {
            p.life -= dt;
            p.vel.y += p.gravity * dt;
            p.vel -= p.vel * std::min(1.f, p.drag * dt);
            p.pos += p.vel * dt;
        }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const P& p) { return p.life <= 0.f; }),
                     parts_.end());
    }

    void draw(sf::RenderTarget& target) {
        if (parts_.empty()) return;
        va_.clear();
        va_.setPrimitiveType(sf::PrimitiveType::Triangles);
        for (const auto& p : parts_) {
            float t = p.life / p.maxLife;
            float s = p.shrink ? p.size * (0.4f + 0.6f * t) : p.size;
            sf::Color c = p.color;
            c.a = static_cast<std::uint8_t>(c.a * std::min(1.f, t * 1.5f));
            sf::Vector2f a = p.pos - sf::Vector2f(s / 2, s / 2);
            sf::Vector2f b = a + sf::Vector2f(s, 0), d = a + sf::Vector2f(0, s), e = a + sf::Vector2f(s, s);
            va_.append({a, c});
            va_.append({b, c});
            va_.append({e, c});
            va_.append({a, c});
            va_.append({e, c});
            va_.append({d, c});
        }
        target.draw(va_);
    }

    void clear() { parts_.clear(); }

private:
    std::vector<P> parts_;
    sf::VertexArray va_;
    std::mt19937 rng_{1234};
};
