// Entity.hpp - abstract base for everything that moves and is drawn with a sprite.
#pragma once

#include <SFML/Graphics.hpp>

class Entity {
public:
    // sf::Sprite has no default constructor in SFML 3, so every entity must be
    // created with the texture its sprite starts with.
    explicit Entity(const sf::Texture& texture) : sprite(texture) {}
    virtual ~Entity() = default;

    // Advance the entity by dt seconds.
    virtual void update(float dt) = 0;

    // Default draw: just the sprite.
    virtual void draw(sf::RenderWindow& window) { window.draw(sprite); }

    // Collision box in world space (default: the sprite bounds).
    virtual sf::FloatRect getBounds() const { return sprite.getGlobalBounds(); }

    sf::Vector2f getVelocity() const { return velocity; }

protected:
    sf::Sprite sprite;
    sf::Vector2f velocity{0.f, 0.f};
};
