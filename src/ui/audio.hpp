// The game's sound effects and music, played through tabletop-kit's audio.
// Everything is optional: with no audio device the game runs silently.
#pragma once
#include <string>

#include "tabletop/ui/audio.hpp"

namespace pio {

enum class Sfx { Click, Dice, Build, Trade, Card, Robber, Turn, Win, Bad, Count };

class Audio : public tabletop::Audio {
public:
    // Loads assets/sfx_*.wav (in Sfx order) and assets/music.wav.
    bool init(const std::string& assetRoot) {
        return tabletop::Audio::init(assetRoot,
                                     {"sfx_click", "sfx_dice", "sfx_build", "sfx_trade", "sfx_card", "sfx_robber",
                                      "sfx_turn", "sfx_win", "sfx_bad"},
                                     "music");
    }
    void play(Sfx s) { tabletop::Audio::play(static_cast<int>(s)); }
};

} // namespace pio
