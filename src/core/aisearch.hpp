// Expert computer players think ahead on their own turn. For each move worth
// considering (what the ordinary AI would do, ending the turn, each thing it
// can build or buy), the search plays the game on a couple of rounds many
// times, with everyone then playing as the ordinary AI. Each time, the other
// players' hidden cards (their hands, their unplayed development cards and
// the deck) are dealt afresh and the dice are new, so it never peeks at what
// it can't see. It takes the move that comes out best on average.
//
// The amount of work is fixed (never a clock), so it plays exactly the same
// on every machine. It is slow, so the game runs it a little each frame:
// AiSearch can be stepped one play-out at a time.
#pragma once
#include <cstdint>
#include <vector>

#include "core/game.hpp"

namespace pio {

// Does player p think ahead for this decision? (An Expert computer player on
// its own turn, free to act.)
bool aiWantsSearch(const Game& g, int p);

class AiSearch {
public:
    // Starts thinking about player p's next move in g. If there is only one
    // move worth considering, the search is done at once.
    void start(const Game& g, int p);
    // One play-out. Returns true once the search is finished.
    bool step();
    bool done() const { return started_ && next_ >= total_; }
    bool started() const { return started_; }
    // Still the same decision? (Same game, same moment, same player.)
    bool matches(const Game& g, int p) const;
    Action result() const;
    float progress() const { return total_ ? static_cast<float>(next_) / static_cast<float>(total_) : 1.0f; }
    void clear() { started_ = false; }
    int candidates() const { return static_cast<int>(cands_.size()); }

private:
    Game base_;
    int p_ = -1;
    bool started_ = false;
    std::vector<Action> cands_;
    std::vector<long long> score_;
    int next_ = 0, total_ = 0;
};

// Thinks it through to the end in one go (for tests and tools).
Action aiSearchChoose(const Game& g, int p);

// How many play-outs per move and how many player turns each looks ahead
// (for tests and tuning).
struct AiSearchSize {
    int rollouts = 16;
    int turns = 8;
};
extern AiSearchSize gAiSearchSize;

} // namespace pio
