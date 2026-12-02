// Computer players. aiChoose() returns the next action for a player who is in
// waitingOn(); it is deterministic for a given game state. The AI only uses
// public information plus its own hand (it never looks at others' cards).
#pragma once
#include "core/game.hpp"

namespace pio {

Action aiChoose(const Game& g, int p); // plays at the player's aiLevel

// Off-turn trading: a computer player who is not on turn may propose a trade
// to the player who is (at most one proposal a turn). Returns true and the
// Offer action if player p wants to; aiProposalToCurrent() asks every other
// computer player in turn order. Drivers call it when the player on turn is
// in the Main phase with no offer open.
bool aiPropose(const Game& g, int p, Action& out);
bool aiProposalToCurrent(const Game& g, Action& out);

const char* aiLevelName(int level); // "Beginner" ... "Expert"
const char* aiStyleName(int style); // "Balanced", "Aggressive", ... (hidden in play; for tests)

// Rough placement value of an intersection for player p (used by the AI and
// to show hints).
float vertexValue(const Game& g, int p, int v);

// For the look-ahead search (aisearch.hpp): the road player p would build
// toward its next place (-1 if none), and how much p's play style values
// resource r, in percent (100 = as usual).
int aiRoadToward(const Game& g, int p);
int aiStyleResPercent(const Game& g, int p, int r);

} // namespace pio
