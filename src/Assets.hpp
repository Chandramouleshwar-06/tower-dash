// Assets.hpp - owns every texture, the font and every sound buffer.
//
// Resources live in std::unique_ptr so their addresses never change: sf::Sprite,
// sf::Text and sf::Sound only store a reference/pointer to their resource, so
// the resource must outlive and never move relative to the objects using it.
#pragma once

#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>

#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

class Assets {
public:
    // Loads everything. Returns false (and prints which file) on any failure.
    bool loadAll() {
        bool ok = true;
        const std::vector<std::string> textures = {
            "SteamMan_idle", "SteamMan_run", "SteamMan_jump", "SteamMan_climb",
            "SteamMan_dash", "SteamMan_wall", "SteamMan_death",
            "tiles_factory", "tiles_foundry", "tiles_server", "bg_city",
            "spikes", "door_closed", "door_locked", "patrol_bot", "drone", "turret",
            "bolt", "fireball", "steam_vent", "crusher", "electric_fence",
            "steam_flood", "molten_flood", "moving_platform", "debris", "shockwave",
            "cog", "keycard", "checkpoint", "dash_core", "wall_gloves", "medal",
            "lever", "icons", "boss_golem", "boss_furnace", "boss_drill"};
        for (const auto& name : textures) {
            auto tex = std::make_unique<sf::Texture>();
            const std::string path = "assets/textures/" + name + ".png";
            if (!tex->loadFromFile(path)) {
                std::cerr << "[assets] failed to load " << path << "\n";
                ok = false;
                continue;
            }
            tex->setSmooth(false);  // crisp pixel art
            tex->setRepeated(name == "bg_city" || name == "steam_flood" || name == "molten_flood");
            textures_[name] = std::move(tex);
        }

        if (!font.openFromFile("assets/fonts/retro_font.ttf")) {
            std::cerr << "[assets] failed to load assets/fonts/retro_font.ttf\n";
            ok = false;
        }
        font.setSmooth(false);

        const std::vector<std::string> sounds = {
            "jump", "land", "dash", "death", "checkpoint", "cog", "key", "door", "break",
            "boss_hit", "shoot", "steam", "crush", "zap", "pickup", "select", "win"};
        for (const auto& name : sounds) {
            auto buf = std::make_unique<sf::SoundBuffer>();
            const std::string path = "assets/sounds/" + name + ".wav";
            if (!buf->loadFromFile(path)) {
                std::cerr << "[assets] failed to load " << path << "\n";
                ok = false;
                continue;
            }
            sounds_[name] = std::move(buf);
        }
        return ok;
    }

    const sf::Texture& tex(const std::string& name) const {
        auto it = textures_.find(name);
        if (it == textures_.end()) throw std::runtime_error("missing texture: " + name);
        return *it->second;
    }

    const sf::SoundBuffer* sound(const std::string& name) const {
        auto it = sounds_.find(name);
        return it == sounds_.end() ? nullptr : it->second.get();
    }

    sf::Font font;

private:
    std::map<std::string, std::unique_ptr<sf::Texture>> textures_;
    std::map<std::string, std::unique_ptr<sf::SoundBuffer>> sounds_;
};
