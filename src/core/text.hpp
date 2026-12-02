// Every name the player sees, in one table, and the wording of log events.
// The rules code never prints anything itself.
#pragma once
#include <string>

#include "core/game.hpp"

namespace pio::text {

const char* resource(int r);     // "Brick" ...
const char* resourceKey(int r);  // asset name part: "brick" ...
const char* terrain(Terrain t);
const char* terrainKey(Terrain t);
const char* dev(Dev d);
const char* devKey(Dev d);
const char* devHelp(Dev d);
const char* harbor(int kind);    // "3:1" or "2:1 Ore"
const char* longestRoad();
const char* largestArmy();
const char* robber();
const char* settlement();
const char* city();
const char* road();

std::string handText(const Hand& h); // "2 Brick, 1 Ore" ("nothing" if empty)

constexpr int kSeeAll = -2; // a viewer who sees every private detail (all-computer games)

// The log line for an event as seen by `viewer` (-1 = nobody's private view, kSeeAll = everything).
std::string describe(const Game& g, const Event& e, int viewer);

} // namespace pio::text
