// UI.hpp - small helpers for pixel-font text and clickable buttons.
#pragma once

#include <SFML/Graphics.hpp>

#include <cmath>
#include <cstdio>
#include <string>

namespace ui {

enum class Align { Left, Center, Right };

// Draw a line of text. Position is the top edge; alignment is horizontal.
inline sf::FloatRect text(sf::RenderTarget& target, const sf::Font& font, const std::string& str, unsigned size,
                          sf::Vector2f pos, sf::Color color = sf::Color::White, Align align = Align::Left,
                          float outline = 2.f, sf::Color outlineColor = sf::Color(20, 14, 26)) {
    sf::Text t(font, str, size);
    t.setFillColor(color);
    t.setOutlineThickness(outline);
    t.setOutlineColor(outlineColor);
    sf::FloatRect b = t.getLocalBounds();
    float ox = b.position.x;
    if (align == Align::Center) ox = b.position.x + b.size.x / 2.f;
    if (align == Align::Right) ox = b.position.x + b.size.x;
    t.setOrigin({std::round(ox), std::round(b.position.y)});
    t.setPosition({std::round(pos.x), std::round(pos.y)});
    target.draw(t);
    return t.getGlobalBounds();
}

struct Button {
    sf::FloatRect rect;
    std::string label;
    bool enabled = true;

    bool contains(sf::Vector2f p) const { return rect.contains(p); }
};

inline void panel(sf::RenderTarget& target, sf::FloatRect r, sf::Color fill = sf::Color(14, 16, 28, 210),
                  sf::Color border = sf::Color(90, 220, 210, 200)) {
    sf::RectangleShape s(r.size);
    s.setPosition(r.position);
    s.setFillColor(fill);
    s.setOutlineThickness(2.f);
    s.setOutlineColor(border);
    target.draw(s);
}

inline void button(sf::RenderTarget& target, const sf::Font& font, const Button& b, bool hot, unsigned size = 16) {
    sf::Color fill = hot ? sf::Color(60, 150, 140, 235) : sf::Color(24, 28, 44, 225);
    sf::Color border = hot ? sf::Color(170, 255, 240) : sf::Color(90, 120, 140);
    if (!b.enabled) {
        fill = sf::Color(30, 30, 36, 200);
        border = sf::Color(60, 60, 70);
    }
    panel(target, b.rect, fill, border);
    sf::Color tc = b.enabled ? (hot ? sf::Color(255, 255, 220) : sf::Color(220, 225, 235)) : sf::Color(110, 110, 120);
    text(target, font, b.label, size,
         {b.rect.position.x + b.rect.size.x / 2.f, b.rect.position.y + (b.rect.size.y - size) / 2.f}, tc, Align::Center);
}

inline std::string formatTime(float seconds) {
    if (seconds < 0.f) seconds = 0.f;
    int total = static_cast<int>(seconds);
    int m = total / 60, s = total % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return buf;
}

inline std::string formatTimePrecise(float seconds) {
    if (seconds < 0.f) seconds = 0.f;
    int total = static_cast<int>(seconds);
    int m = total / 60, s = total % 60, cs = static_cast<int>((seconds - total) * 100.f);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%02d:%02d.%02d", m, s, cs);
    return buf;
}

}  // namespace ui
