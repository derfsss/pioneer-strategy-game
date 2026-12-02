// Sound effects and looping music through SDL3 audio streams. Everything is
// optional: if there is no audio device the game runs silently.
#pragma once
#include <SDL3/SDL.h>

#include <string>

namespace pio {

enum class Sfx { Click, Dice, Build, Trade, Card, Robber, Turn, Win, Bad, Count };

class Audio {
public:
    ~Audio();
    bool init(const std::string& assetRoot);
    void play(Sfx s);
    void update();                           // keeps the music queued
    void setVolumes(int music, int effects); // 0..10 each
    bool available() const { return dev_ != 0; }

private:
    struct Clip {
        Uint8* data = nullptr;
        Uint32 len = 0;
        SDL_AudioSpec spec{};
    };
    static constexpr int kVoices = 6;
    bool load(Clip& c, const std::string& path);

    SDL_AudioDeviceID dev_ = 0;
    Clip clips_[static_cast<int>(Sfx::Count)];
    Clip music_;
    SDL_AudioStream* musicStream_ = nullptr;
    SDL_AudioStream* voices_[kVoices]{};
    int nextVoice_ = 0;
    float musicGain_ = 0.5f, sfxGain_ = 0.7f;
};

} // namespace pio
