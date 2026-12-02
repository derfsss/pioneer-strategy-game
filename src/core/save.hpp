// Save files are plain text: the seed, the rule options, the players, and
// every action taken. Loading replays the actions, so a save is small, the
// same on every platform (no byte-order issues) and checks itself: a save that
// doesn't replay cleanly is rejected.
#pragma once
#include <string>

#include "core/game.hpp"

namespace pio {

std::string saveGame(const Game& g);
bool loadGame(const std::string& text, Game& out, std::string* error = nullptr);

} // namespace pio
