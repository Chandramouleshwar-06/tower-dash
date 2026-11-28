// Audio.hpp - pooled sound effects + one streamed music track.
#pragma once

#include "Assets.hpp"

#include <SFML/Audio.hpp>

#include <algorithm>
#include <string>
#include <vector>

class Audio {
public:
    explicit Audio(const Assets& assets) : assets_(assets) {
        // sf::Sound has no default constructor in SFML 3: seed the pool with any buffer.
        const sf::SoundBuffer* seed = assets_.sound("select");
        if (seed) {
            for (int i = 0; i < 24; ++i) pool_.emplace_back(*seed);
        }
    }

    // Play a one-shot effect. pitch lets repeated sounds vary slightly.
    void play(const std::string& name, float volumeScale = 1.f, float pitch = 1.f) {
        const sf::SoundBuffer* buf = assets_.sound(name);
        if (!buf || pool_.empty() || sfxVolume <= 0.f) return;
        for (auto& s : pool_) {
            if (s.getStatus() != sf::Sound::Status::Playing) {
                s.setBuffer(*buf);
                s.setVolume(std::clamp(sfxVolume * volumeScale, 0.f, 100.f));
                s.setPitch(pitch);
                s.play();
                return;
            }
        }
    }

    // Switch looping music (no-op if that track is already playing).
    void playMusic(const std::string& track) {
        if (track == currentTrack_ && music_.getStatus() == sf::Music::Status::Playing) return;
        music_.stop();
        currentTrack_ = track;
        if (track.empty()) return;
        if (!music_.openFromFile("assets/sounds/music_" + track + ".wav")) return;
        music_.setLooping(true);
        music_.setVolume(musicVolume);
        music_.play();
    }

    void stopMusic() {
        music_.stop();
        currentTrack_.clear();
    }

    void setMusicVolume(float v) {
        musicVolume = std::clamp(v, 0.f, 100.f);
        music_.setVolume(musicVolume);
    }

    float musicVolume = 45.f;
    float sfxVolume = 70.f;

private:
    const Assets& assets_;
    std::vector<sf::Sound> pool_;
    sf::Music music_;
    std::string currentTrack_;
};
