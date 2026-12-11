// The game's random number generator: tabletop-kit's seeded generator
// (identical on every system, so a seed plus the action list replays a game
// exactly) with a die roll added.
#pragma once
#include "tabletop/rng.hpp"

namespace pio {

class Rng : public tabletop::Rng {
public:
    using tabletop::Rng::Rng;

    int die() { return 1 + below(6); }
};

} // namespace pio
