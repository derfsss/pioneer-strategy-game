// The rule set: every number the game uses, in one place, so that
// variants and expansions change data rather than code.
#pragma once
#include "core/types.hpp"

namespace pio {

struct RuleSet {
    int minPlayers = 3;
    int maxPlayers = 4;
    int vpToWin = 10;
    int handLimit = 7;           // more than this on a 7 means discarding half
    int maxSettlements = 5;
    int maxCities = 4;
    int maxRoads = 15;
    int longestRoadMin = 5;
    int largestArmyMin = 3;
    int bonusVp = 2;             // each of the two bonus titles
    int bankPerResource = 19;
    std::array<int, kNumDev> devDeck{14, 2, 2, 2, 5};

    Hand costRoad = hand(1, 1, 0, 0, 0);
    Hand costSettlement = hand(1, 1, 1, 1, 0);
    Hand costCity = hand(0, 0, 0, 2, 3);
    Hand costDev = hand(0, 0, 1, 1, 1);

    // Trading and building may be combined in any order (the default) or
    // kept as separate steps, in which case a player may not trade after
    // building that turn.
    bool combinedTradeBuild = true;

    // The board: 0 = Pioneer's set-up before save version 4 (older saves only),
    // 1 = the variable (spiral) set-up, 2 = one of Pioneer's preset maps.
    int boardSetup = 1;
    int presetMap = -1;          // which preset; -1 = chosen from the seed
    bool beginnerStart = false;  // preset maps only: starting pieces already placed
    int proposalsPerTurn = 3;    // trade proposals each other player may make to the player on turn
    // Each computer player gets a hidden play style (cautious, aggressive, ...),
    // picked from the seed. Off: every computer player plays the same way.
    bool aiStyles = false;
};

} // namespace pio
