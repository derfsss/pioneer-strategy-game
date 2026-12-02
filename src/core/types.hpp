// Basic value types shared by the whole rules engine. No SDL here.
#pragma once
#include <array>
#include <cstdint>

namespace pio {

// Resources. Index order is fixed: it is used in save files and asset names.
enum class Res : std::uint8_t { Brick, Lumber, Wool, Grain, Ore };
constexpr int kNumRes = 5;

enum class Terrain : std::uint8_t { Hills, Forest, Pasture, Fields, Mountains, Desert, Sea };

// What a terrain produces; -1 for none.
constexpr int terrainResource(Terrain t) {
    switch (t) {
    case Terrain::Hills: return int(Res::Brick);
    case Terrain::Forest: return int(Res::Lumber);
    case Terrain::Pasture: return int(Res::Wool);
    case Terrain::Fields: return int(Res::Grain);
    case Terrain::Mountains: return int(Res::Ore);
    default: return -1;
    }
}

// Development cards. Index order is fixed (save files).
enum class Dev : std::uint8_t { Knight, RoadBuilding, Plenty, Monopoly, VictoryPoint };
constexpr int kNumDev = 5;

// Harbour kinds: 0..4 = 2:1 for that resource, 5 = generic 3:1.
constexpr int kHarborAny = 5;

using Hand = std::array<int, kNumRes>;

inline int total(const Hand& h) {
    int t = 0;
    for (int v : h) t += v;
    return t;
}
inline bool covers(const Hand& have, const Hand& need) {
    for (int i = 0; i < kNumRes; ++i)
        if (have[i] < need[i]) return false;
    return true;
}
inline void add(Hand& a, const Hand& b) {
    for (int i = 0; i < kNumRes; ++i) a[i] += b[i];
}
inline void sub(Hand& a, const Hand& b) {
    for (int i = 0; i < kNumRes; ++i) a[i] -= b[i];
}
inline Hand hand(int brick, int lumber, int wool, int grain, int ore) { return {brick, lumber, wool, grain, ore}; }

// Dice probability of a number token, in 36ths ("pips").
constexpr int pips(int number) {
    if (number < 2 || number > 12 || number == 7) return 0;
    return 6 - (number > 7 ? number - 7 : 7 - number);
}

} // namespace pio
