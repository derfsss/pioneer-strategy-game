#include "core/ai.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace pio {

namespace {

enum class Goal { None, City, Settlement, Road, Dev, Trail };

// What each skill level does. Lower levels misjudge placements (noise), spend
// on whatever they can afford instead of saving, discard carelessly, trade
// badly and ignore some tools; higher levels plan their starting places for
// cities, guard against the leader, keep a road ahead and use their rangers.
// (Tuned with `pioneertests study` and `duel`.)
struct Skill {
    float noise;        // random error added to placement scores (in pips)
    float skipBuild;    // chance of not building on a turn although able
    float impulse;      // chance a turn starts by spending on a road or card it doesn't need
    bool sloppyDiscard; // discards without thinking about what it is saving for
    float cityRes;      // how much more ore and grain count when choosing a place
    bool expandAhead;   // builds a road toward its next place while saving for the settlement
    bool roadsWhileSaving; // builds roads toward new places while saving for a city
    bool knightHits;    // plays rangers to rob a rival, not only to free itself
    bool bankTrades;    // trades with the bank toward a goal
    int maxOffers;      // offers to other players per turn
    float acceptMargin; // gain needed over loss to accept a trade
    int leaderGuard;    // won't trade with anyone this close to winning (0 = no check)
    float leaderWeight; // how much the robber prefers the points leader (0 = random robber)
    bool useProgress;   // plays Good Harvest, Market Corner, Trailblazers
    bool chaseArmy;     // plays rangers to win the Largest Patrol
    bool expert;        // harbour planning, 2-for-1 offers, sharper Market Corner
    bool roadRace;      // builds a road when it would take the Longest Trail
    float sameNumber;   // share of a hex's value lost when its number is one it already collects on (spread the dice)
};
const Skill kSkills[kAiLevels] = {
    // noise skip  impulse sloppy cityRes ahead  saving hits   bank   offers margin guard robber prog   army   expert race   same
    {20.0f, 0.05f, 0.35f, true,  1.00f, false, false, false, true,  0, -0.2f, 0, 0.0f,  false, false, false, false, 0.0f}, // Beginner
    {4.0f,  0.05f, 0.20f, false, 1.00f, false, false, false, true,  1, -0.1f, 0, 0.1f,  true,  false, false, false, 0.0f}, // Easy
    {1.0f,  0.00f, 0.00f, false, 1.00f, false, false, false, true,  2, 0.15f, 2, 0.2f,  true,  true,  false, false, 0.0f}, // Normal
    {0.0f,  0.00f, 0.00f, false, 1.15f, false, false, false, true,  3, 0.30f, 3, 0.35f, true,  true,  false, true,  0.15f}, // Hard
    {0.0f,  0.00f, 0.00f, false, 1.30f, true,  true,  true,  true,  3, 0.40f, 3, 0.5f,  true,  true,  true,  true,  0.3f}, // Expert
};

const Skill& skill(const Game& g, int p) { return kSkills[g.players[p].aiLevel]; }


// A hidden play style: what a computer player prefers, on top of its skill.
// A style never switches on something its skill level leaves off; it only
// leans the choices the level already makes.
struct Style {
    const char* name;
    float cityPref;    // in cards: above 0 favours cities over new settlements, below 0 the reverse
    bool devFirst;     // development cards before roads to new places (on alternate turns)
    bool spareDev;     // buys development cards with cards the goal doesn't need
    float robberLead;  // added to how much the robber picks on the points leader
    bool knightHits;   // plays rangers to rob others, not only to free itself (levels that chase the army)
    int extraOffers;   // more offers to the table each turn (levels that trade)
    float marginAdj;   // added to the gain needed to accept a trade
    int guardAdj;      // won't trade with players this much nearer to winning (levels that guard)
    int spendEarly;    // spends down a big hand this many cards sooner
    float contest;     // extra value of places an opponent could reach soon
    int roadDepth;     // how far it looks for new places to settle
    bool expandAhead;  // builds a road toward a new place while still saving for the settlement
    int proposals;     // proposals to the player on turn, each turn
    // The plan it plays for. These shape where it settles, so each style starts
    // differently, and what it saves for.
    std::array<float, kNumRes> res; // how much each resource counts when choosing a place (brick lumber wool grain ore)
    float harbor;      // how much harbours count (1 = as usual)
    float variety;     // added to the bonus for a resource it doesn't get yet
    float devGoal;     // share of the cost: development cards compete with building (levels that chase the army)
    float trailGoal;   // in cards: the Longest Trail competes with building (levels that chase the army)
};
const Style kStyles[kAiStyles] = {
    // name           city   devF   spDev  robber knight offers margin guard spend contest depth ahead props
    //                res: brick lumber wool grain ore            harbor variety dev   trail
    {"Balanced",      0.0f,  false, false, 0.0f,  false, 0,     0.0f,  0,    0,    0.0f,   4,    false, 1,
                      {1.00f, 1.00f, 1.00f, 1.00f, 1.00f},        1.0f,  0.0f,   0.0f, 0.0f},
    {"Expander",      0.0f,  false, false, 0.0f,  false, 0,     0.0f,  0,    0,    0.3f,   6,    true,  1,
                      {1.25f, 1.25f, 1.00f, 1.20f, 1.00f},        1.0f,  0.0f,   0.0f, 0.0f},
    {"City builder",  2.0f,  true,  true,  0.0f,  false, 0,     0.0f,  0,    0,    0.0f,   4,    false, 1,
                      {0.80f, 0.80f, 0.90f, 1.25f, 1.30f},        1.0f,  0.0f,   0.0f, 0.0f},
    {"Aggressive",    0.5f,  true,  true,  0.5f,  true,  0,     0.1f,  0,    0,    0.2f,   4,    false, 1,
                      {1.00f, 1.00f, 1.25f, 1.10f, 1.15f},        1.0f,  0.0f,   0.10f, 0.0f},
    {"Cautious",      0.5f,  false, false, 0.0f,  false, -1,    0.10f, 1,    1,    0.0f,   4,    false, 0,
                      {1.00f, 1.00f, 1.00f, 1.00f, 1.00f},        1.0f,  0.5f,   0.0f, 0.0f},
    {"Trader",        0.0f,  false, false, 0.0f,  false, 2,    -0.1f,  0,    0,    0.0f,   4,    false, 2,
                      {1.00f, 1.00f, 1.00f, 1.00f, 1.00f},        2.0f,  0.0f,   0.0f, 0.0f},
    {"Spoiler",       0.0f,  false, false, 0.8f,  false, 0,     0.1f,  1,    0,    0.8f,   5,    false, 1,
                      {1.00f, 1.00f, 1.00f, 1.00f, 1.00f},        1.0f,  0.0f,   0.0f, 0.0f},
    {"Road builder",  0.0f,  false, false, 0.0f,  false, 0,     0.0f,  0,    0,    0.2f,   6,    true,  1,
                      {1.30f, 1.30f, 0.90f, 1.10f, 0.95f},        1.0f,  0.0f,   0.0f, 0.5f},
};

const Style& style(const Game& g, int p) {
    int s = g.players[p].aiStyle;
    return kStyles[s >= 0 && s < kAiStyles ? s : 0];
}

int maxOffers(const Game& g, int p) {
    int m = skill(g, p).maxOffers;
    return m > 0 ? std::max(1, m + style(g, p).extraOffers) : 0;
}
int leaderGuard(const Game& g, int p) {
    int lg = skill(g, p).leaderGuard;
    return lg > 0 ? lg + style(g, p).guardAdj : 0;
}
float acceptMargin(const Game& g, int p) { return skill(g, p).acceptMargin + style(g, p).marginAdj; }

// Deterministic "random" number in [0,1) for this moment of the game.
float jitter(const Game& g, int p, std::uint64_t salt) {
    std::uint64_t z = g.seed ^ (static_cast<std::uint64_t>(g.history.size()) * 0x9E3779B97F4A7C15ull) ^
                      (static_cast<std::uint64_t>(p + 1) << 40) ^ (salt * 0xD1B54A32D192ED03ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<float>(z >> 40) / static_cast<float>(1ull << 24);
}

int nPlayers(const Game& g) { return static_cast<int>(g.players.size()); }

// How much the player already produces of each resource, in pips.
std::array<float, kNumRes> production(const Game& g, int p) {
    std::array<float, kNumRes> prod{};
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        if (g.vertOwner[v] != p) continue;
        for (int h : g.board.verts[v].hexes) {
            int r = terrainResource(g.board.hexes[h].terrain);
            if (r >= 0) prod[r] += static_cast<float>(pips(g.board.hexes[h].number) * g.vertLevel[v]);
        }
    }
    return prod;
}

// Resources that are rare on this board are worth more.
std::array<float, kNumRes> scarcity(const Game& g) {
    std::array<float, kNumRes> s{};
    float sum = 0;
    for (const Hex& h : g.board.hexes) {
        int r = terrainResource(h.terrain);
        if (r >= 0) s[r] += static_cast<float>(pips(h.number));
    }
    for (float v : s) sum += v;
    for (float& v : s) v = v > 0 ? (sum / kNumRes) / v : 2.0f;
    return s;
}

bool emptyAndSpaced(const Game& g, int v) {
    if (g.vertOwner[v] >= 0) return false;
    for (int w : g.board.verts[v].adj)
        if (g.vertOwner[w] >= 0) return false;
    return true;
}

Hand missingFor(const Hand& have, const Hand& cost) {
    Hand m{};
    for (int r = 0; r < kNumRes; ++r) m[r] = std::max(0, cost[r] - have[r]);
    return m;
}

int countThisTurn(const Game& g, int p, Act t) {
    int c = 0;
    for (auto it = g.history.rbegin(); it != g.history.rend(); ++it) {
        if (it->type == Act::EndTurn) break;
        if (it->player == p && it->type == t) ++c;
    }
    return c;
}

// Has p already offered exactly these terms (giving h1 for h2) this turn?
bool offeredThisTurn(const Game& g, int p, const Hand& h1, const Hand& h2) {
    for (auto it = g.history.rbegin(); it != g.history.rend(); ++it) {
        if (it->type == Act::EndTurn) break;
        if (it->player == p && it->type == Act::Offer && it->h1 == h1 && it->h2 == h2) return true;
    }
    return false;
}

// Breadth-first search out from the player's road network to the best place
// for a new settlement. Returns the first edge to build, or -1.
// Could another player reach v soon (one of their roads at v or next to it)?
bool contested(const Game& g, int p, int v) {
    for (int e : g.board.verts[v].edges)
        if (g.edgeOwner[e] >= 0 && g.edgeOwner[e] != p) return true;
    for (int w : g.board.verts[v].adj)
        for (int e : g.board.verts[w].edges)
            if (g.edgeOwner[e] >= 0 && g.edgeOwner[e] != p) return true;
    return false;
}

int roadTowardBestSpot(const Game& g, int p, int maxDepth = -1) {
    if (maxDepth < 0) maxDepth = style(g, p).roadDepth;
    if (skill(g, p).expandAhead) maxDepth = std::max(maxDepth, 6);
    const float contest = style(g, p).contest;
    const size_t NV = g.board.verts.size();
    std::vector<int> dist(NV, -1), firstEdge(NV, -1);
    std::queue<int> q;
    for (size_t v = 0; v < NV; ++v) {
        bool mine = g.vertOwner[v] == p;
        if (!mine && g.vertOwner[v] < 0)
            for (int e : g.board.verts[v].edges)
                if (g.edgeOwner[e] == p) mine = true;
        if (mine) {
            dist[v] = 0;
            q.push(static_cast<int>(v));
        }
    }
    int bestEdge = -1;
    float best = 0;
    while (!q.empty()) {
        int v = q.front();
        q.pop();
        if (dist[v] >= maxDepth) continue;
        if (dist[v] > 0 && g.vertOwner[v] >= 0 && g.vertOwner[v] != p) continue;
        for (int e : g.board.verts[v].edges) {
            if (g.edgeOwner[e] >= 0) continue;
            int w = g.board.otherEnd(e, v);
            if (dist[w] >= 0) continue;
            dist[w] = dist[v] + 1;
            firstEdge[w] = dist[v] == 0 ? e : firstEdge[v];
            q.push(w);
            if (emptyAndSpaced(g, w)) {
                float s = vertexValue(g, p, w) / static_cast<float>(dist[w]);
                if (contest > 0 && contested(g, p, w)) s *= 1.0f + contest;
                if (s > best && canPlaceRoad(g, p, firstEdge[w])) {
                    best = s;
                    bestEdge = firstEdge[w];
                }
            }
        }
    }
    return bestEdge;
}

int bestSettlementSpot(const Game& g, int p) {
    int best = -1;
    float bs = -1;
    for (int v : legalSettlementSpots(g, p)) {
        float s = vertexValue(g, p, v) + skill(g, p).noise * jitter(g, p, 1000 + static_cast<std::uint64_t>(v));
        if (g.phase == Phase::Main && style(g, p).contest > 0 && contested(g, p, v)) s *= 1.0f + style(g, p).contest;
        if (s > bs) {
            bs = s;
            best = v;
        }
    }
    return best;
}

int bestCitySpot(const Game& g, int p) {
    int best = -1, bs = -1;
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        if (!canBuildCity(g, p, static_cast<int>(v))) continue;
        int s = 0;
        for (int h : g.board.verts[v].hexes)
            if (static_cast<int>(h) != g.robberHex) s += pips(g.board.hexes[h].number);
        if (s > bs) {
            bs = s;
            best = static_cast<int>(v);
        }
    }
    return best;
}

Action act(Act t, int p, int a = -1, int b = -1) {
    Action x;
    x.type = t;
    x.player = p;
    x.a = a;
    x.b = b;
    return x;
}

// A style's own plan can beat building: development cards (for the Largest
// Patrol) or roads (for the Longest Trail). `score` measures how far off a
// cost is, in the same units as `chosen`; `unit` is one card in those units.
// devGoal is a share of the cost (0.1: a card a tenth further off still wins);
// trailGoal is in cards.
template <class Score>
void styleGoal(const Game& g, int p, Goal& goal, Hand& cost, float chosen, float unit, Score score) {
    const Style& st = style(g, p);
    const Player& P = g.players[p];
    if (!skill(g, p).chaseArmy) return; // Normal and up
    int held = 0;
    for (int d = 0; d < kNumDev; ++d)
        if (d != int(Dev::VictoryPoint)) held += P.dev[d];
    if (st.devGoal > 0 && !g.devDeck.empty() && held == 0) { // one in hand at a time
        // A card costs fewer cards than a city, so compare the share of each cost still missing.
        const float devCost = static_cast<float>(std::max(1, total(g.rules.costDev))) * unit;
        const float goalCost = static_cast<float>(std::max(1, total(cost))) * unit;
        if (score(g.rules.costDev) / devCost - st.devGoal < chosen / goalCost) {
            goal = Goal::Dev;
            cost = g.rules.costDev;
            chosen = score(g.rules.costDev) - st.devGoal * unit;
        }
    }
    if (st.trailGoal > 0 && P.roadsLeft > 0 && g.longestRoadOwner != p) {
        int best = 0;
        for (int q = 0; q < nPlayers(g); ++q)
            if (q != p) best = std::max(best, g.players[q].roadLength);
        if (couldTakeLongestRoad(g, p, best) && score(g.rules.costRoad) - st.trailGoal * unit < chosen) {
            goal = Goal::Trail;
            cost = g.rules.costRoad;
        }
    }
}

Goal chooseGoal(const Game& g, int p, Hand& cost) {
    const Player& P = g.players[p];
    int cityMissing = 99, settleMissing = 99;
    bool hasCity = P.citiesLeft > 0 && bestCitySpot(g, p) >= 0;
    bool hasSpot = P.settlementsLeft > 0 && !legalSettlementSpots(g, p).empty();
    if (P.ai && P.aiLevel == kAiLevels - 1) {
        // Expert: estimate turns to collect each goal from its own dice income
        // (plus a little for trading) instead of just counting missing cards.
        auto prod = production(g, p);
        auto turns = [&](const Hand& cost) {
            Hand m = missingFor(P.res, cost);
            float t = 0;
            for (int r = 0; r < kNumRes; ++r)
                if (m[r] > 0) t = std::max(t, static_cast<float>(m[r]) / (prod[r] / 36.0f + 0.12f));
            return t;
        };
        if (hasCity) cityMissing = static_cast<int>(turns(g.rules.costCity) * 10);
        if (hasSpot) settleMissing = static_cast<int>(turns(g.rules.costSettlement) * 10 + 5);
        if (!hasCity) cityMissing = 1 << 20;
        if (!hasSpot) settleMissing = 1 << 20;
        if (hasCity || hasSpot) {
            // In tenths of a turn; one card is about 15 of them.
            bool city = hasCity && (!hasSpot || cityMissing - static_cast<int>(style(g, p).cityPref * 15) <= settleMissing);
            cost = city ? g.rules.costCity : g.rules.costSettlement;
            Goal goal = city ? Goal::City : Goal::Settlement;
            styleGoal(g, p, goal, cost, static_cast<float>(city ? cityMissing : settleMissing), 15.0f,
                      [&](const Hand& c) { return turns(c) * 10.0f; });
            return goal;
        }
        cityMissing = settleMissing = 99;
    }
    if (hasCity) cityMissing = total(missingFor(P.res, g.rules.costCity));
    if (hasSpot) settleMissing = total(missingFor(P.res, g.rules.costSettlement));
    auto missing = [&](const Hand& c) { return static_cast<float>(total(missingFor(P.res, c))); };
    if (hasCity && (!hasSpot || static_cast<float>(cityMissing) - style(g, p).cityPref <= static_cast<float>(settleMissing))) {
        cost = g.rules.costCity;
        Goal goal = Goal::City;
        styleGoal(g, p, goal, cost, static_cast<float>(cityMissing), 1.0f, missing);
        return goal;
    }
    if (settleMissing < 99) {
        cost = g.rules.costSettlement;
        Goal goal = Goal::Settlement;
        styleGoal(g, p, goal, cost, static_cast<float>(settleMissing), 1.0f, missing);
        return goal;
    }
    if (style(g, p).devFirst && !g.devDeck.empty() && g.turn % 2 == 0) {
        cost = g.rules.costDev;
        return Goal::Dev;
    }
    if (P.settlementsLeft > 0 && P.roadsLeft > 0 && roadTowardBestSpot(g, p) >= 0) {
        cost = g.rules.costRoad;
        return Goal::Road;
    }
    if (!g.devDeck.empty()) {
        cost = g.rules.costDev;
        return Goal::Dev;
    }
    // Nothing else left to build: take the Longest Trail if the roads left can do it.
    if (P.roadsLeft > 0 && g.longestRoadOwner != p) {
        int best = 0;
        for (int q = 0; q < nPlayers(g); ++q)
            if (q != p) best = std::max(best, g.players[q].roadLength);
        if (couldTakeLongestRoad(g, p, best)) {
            cost = g.rules.costRoad;
            return Goal::Trail;
        }
    }
    cost = Hand{};
    return Goal::None;
}

// The road that does most for p's longest road: the longest after this road,
// or after this road and one more (so a gap of two can be closed).
int bestTrailRoad(const Game& g, int p) {
    int bestEdge = -1, bestLen = -1;
    for (int e : legalRoadSpots(g, p)) {
        int len = longestRoad(g, p, e);
        if (g.players[p].roadsLeft > 1) {
            Game t = g;
            t.edgeOwner[e] = p;
            t.players[p].roadsLeft--;
            for (int e2 : legalRoadSpots(t, p)) len = std::max(len, longestRoad(t, p, e2) - 1);
        }
        if (len > bestLen) {
            bestLen = len;
            bestEdge = e;
        }
    }
    return bestEdge;
}

int discardChoice(const Game& g, int p, Hand& out) {
    const Player& P = g.players[p];
    Hand cost{};
    chooseGoal(g, p, cost);
    Hand h = P.res;
    out = Hand{};
    if (skill(g, p).sloppyDiscard) {
        // Whatever comes to hand first.
        for (int k = 0; k < g.discardOwed[p]; ++k) {
            int r = static_cast<int>(jitter(g, p, 6000 + static_cast<std::uint64_t>(k)) * kNumRes) % kNumRes;
            while (h[r] == 0) r = (r + 1) % kNumRes;
            h[r]--;
            out[r]++;
        }
        return total(out);
    }
    for (int k = 0; k < g.discardOwed[p]; ++k) {
        int pick = -1, bestSurplus = -100;
        for (int r = 0; r < kNumRes; ++r) {
            if (h[r] == 0) continue;
            int surplus = h[r] - cost[r];
            if (pick < 0 || surplus > bestSurplus || (surplus == bestSurplus && h[r] > h[pick])) {
                bestSurplus = surplus;
                pick = r;
            }
        }
        if (pick < 0) break;
        h[pick]--;
        out[pick]++;
    }
    return total(out);
}

int robberTarget(const Game& g, int p) {
    int best = -1;
    float bs = -1e9f;
    float lw = skill(g, p).leaderWeight;
    if (lw > 0) lw += style(g, p).robberLead;
    for (size_t hi = 0; hi < g.board.hexes.size(); ++hi) {
        if (static_cast<int>(hi) == g.robberHex || g.board.hexes[hi].terrain == Terrain::Sea) continue;
        const Hex& h = g.board.hexes[hi];
        float s = 0;
        for (int v : h.verts) {
            int o = g.vertOwner[v];
            if (o < 0) continue;
            float w = static_cast<float>(pips(h.number) * g.vertLevel[v]);
            if (o == p) s -= 100 + w;
            else s += w * (1.0f + lw * static_cast<float>(publicVp(g, o))) + (total(g.players[o].res) > 0 ? 1 : 0);
        }
        if (lw == 0.0f && s > -50) s = jitter(g, p, 2000 + hi); // beginners pick any hex
        if (s > bs) {
            bs = s;
            best = static_cast<int>(hi);
        }
    }
    return best;
}

bool robberOnMe(const Game& g, int p) {
    if (g.robberHex < 0) return false;
    const Hex& h = g.board.hexes[g.robberHex];
    if (h.number == 0) return false;
    for (int v : h.verts)
        if (g.vertOwner[v] == p) return true;
    return false;
}

// How much the player wants each resource right now.
std::array<float, kNumRes> wants(const Game& g, int p) {
    Hand cost{};
    chooseGoal(g, p, cost);
    auto sc = scarcity(g);
    const Hand& have = g.players[p].res;
    std::array<float, kNumRes> w{};
    for (int r = 0; r < kNumRes; ++r) {
        w[r] = 0.6f + 0.2f * sc[r];
        if (cost[r] > have[r]) w[r] += 1.0f;
        else if (have[r] > cost[r] + 1) w[r] -= 0.3f;
    }
    return w;
}

Action mainTurn(const Game& g, int p) {
    const Player& P = g.players[p];

    // Development cards first: they can unlock the rest of the turn.
    if (canPlayDev(g, p, Dev::Knight)) {
        int h = g.largestArmyOwner;
        // Play towards the Largest Patrol when the rangers in hand are enough to take it.
        const int reach = P.knights + P.dev[int(Dev::Knight)];
        bool grabArmy = skill(g, p).chaseArmy && reach >= g.rules.largestArmyMin &&
                        (h < 0 || (h != p && reach > g.players[h].knights));
        // An aggressive player also uses rangers just to rob whoever is level with or ahead of it.
        bool hit = false;
        if ((style(g, p).knightHits || skill(g, p).knightHits) && skill(g, p).chaseArmy)
            for (int q = 0; q < nPlayers(g); ++q)
                if (q != p && publicVp(g, q) >= publicVp(g, p) && total(g.players[q].res) >= 3) hit = true;
        if (robberOnMe(g, p) || grabArmy || hit) return act(Act::PlayKnight, p);
    }
    const Skill& sk = skill(g, p);
    const Style& st = style(g, p);
    if (sk.useProgress && canPlayDev(g, p, Dev::Monopoly)) {
        auto mine = production(g, p);
        int best = -1;
        float bs = 0;
        for (int r = 0; r < kNumRes; ++r) {
            float opp = 0;
            for (int q = 0; q < nPlayers(g); ++q)
                if (q != p) opp += production(g, q)[r];
            float s = opp - mine[r];
            if (s > bs) {
                bs = s;
                best = r;
            }
        }
        if (best >= 0 && g.turn > (sk.expert ? 6 : 8) && (!sk.expert || bs >= 8)) return act(Act::PlayMonopoly, p, best);
    }

    Hand cost{};
    Goal goal = chooseGoal(g, p, cost);
    // Nothing left to build or buy: a ranger in hand is the only way left to
    // score (the Largest Patrol), so every level plays them now.
    if (goal == Goal::None && canPlayDev(g, p, Dev::Knight)) return act(Act::PlayKnight, p);

    if (sk.useProgress && canPlayDev(g, p, Dev::Plenty)) {
        Hand m = missingFor(P.res, cost);
        int a = -1, b = -1;
        for (int r = 0; r < kNumRes; ++r)
            for (int k = 0; k < m[r]; ++k) {
                if (a < 0) a = r;
                else if (b < 0) b = r;
            }
        if (a >= 0) {
            if (b < 0) b = (a == int(Res::Ore)) ? int(Res::Grain) : int(Res::Ore);
            Action x = act(Act::PlayPlenty, p, a, b);
            if (isLegal(g, x)) return x;
        }
    }
    if (sk.useProgress && canPlayDev(g, p, Dev::RoadBuilding) && P.settlementsLeft > 0) {
        if (roadTowardBestSpot(g, p) >= 0) {
            Action x = act(Act::PlayRoadBuilding, p);
            if (isLegal(g, x)) return x;
        }
    }

    // Weaker players sometimes just don't get round to building.
    if (sk.skipBuild > 0 && jitter(g, p, 3000 + static_cast<std::uint64_t>(g.turn)) < sk.skipBuild)
        return act(Act::EndTurn, p);

    // Hard and Expert: race for the Longest Trail when one road would take it.
    if (sk.roadRace && canAfford(g, p, g.rules.costRoad) && P.roadsLeft > 0 && g.longestRoadOwner != p) {
        int need = g.longestRoadOwner >= 0 ? g.players[g.longestRoadOwner].roadLength + 1 : g.rules.longestRoadMin;
        if (P.roadLength + 1 >= need) {
            // Would this road take the title? (Strictly longer than every other road.)
            int others = 0;
            for (int q = 0; q < nPlayers(g); ++q)
                if (q != p) others = std::max(others, g.players[q].roadLength);
            for (int e : legalRoadSpots(g, p)) {
                int len = longestRoad(g, p, e);
                if (len >= g.rules.longestRoadMin && len > others) return act(Act::PlaceRoad, p, e);
            }
        }
    }

    // Beginners often spend what they have on a road to nowhere in particular,
    // or a development card, instead of saving for what they need.
    if (sk.impulse > 0 && jitter(g, p, 5000 + static_cast<std::uint64_t>(g.turn)) < sk.impulse &&
        countThisTurn(g, p, Act::PlaceRoad) + countThisTurn(g, p, Act::BuyDev) < 2) {
        if (canAfford(g, p, g.rules.costRoad) && P.roadsLeft > 0) {
            auto spots = legalRoadSpots(g, p);
            if (!spots.empty())
                return act(Act::PlaceRoad, p,
                           spots[static_cast<size_t>(jitter(g, p, 5100) * static_cast<float>(spots.size())) % spots.size()]);
        }
        if (canAfford(g, p, g.rules.costDev) && !g.devDeck.empty()) return act(Act::BuyDev, p);
    }

    // Build whatever the goal is, if we can.
    if (canAfford(g, p, g.rules.costCity) && P.citiesLeft > 0) {
        int v = bestCitySpot(g, p);
        if (v >= 0) return act(Act::BuildCity, p, v);
    }
    if (canAfford(g, p, g.rules.costSettlement)) {
        int v = bestSettlementSpot(g, p);
        if (v >= 0) return act(Act::PlaceSettlement, p, v);
    }
    // An expander keeps a road ahead of its next settlement.
    // An expert also builds toward its next place while saving for a city: roads
    // take lumber and brick, a city grain and ore, so neither waits for the other.
    if (sk.roadsWhileSaving && goal == Goal::City && P.roadsLeft > 0 && P.settlementsLeft > 0 &&
        legalSettlementSpots(g, p).empty() && canAfford(g, p, g.rules.costRoad)) {
        int e = roadTowardBestSpot(g, p);
        if (e >= 0) return act(Act::PlaceRoad, p, e);
    }
    if ((st.expandAhead || sk.expandAhead) && goal == Goal::Settlement && P.roadsLeft > 0 && P.settlementsLeft > 1 &&
        legalSettlementSpots(g, p).size() < 2 && canAfford(g, p, g.rules.costRoad)) {
        int e = roadTowardBestSpot(g, p);
        if (e >= 0) return act(Act::PlaceRoad, p, e);
    }
    if (goal == Goal::Road && canAfford(g, p, g.rules.costRoad)) {
        int e = roadTowardBestSpot(g, p);
        if (e >= 0) return act(Act::PlaceRoad, p, e);
    }
    if (goal == Goal::Dev && canAfford(g, p, g.rules.costDev)) return act(Act::BuyDev, p);
    if (goal == Goal::Trail && canAfford(g, p, g.rules.costRoad)) {
        int e = bestTrailRoad(g, p);
        if (e >= 0) return act(Act::PlaceRoad, p, e);
    }

    // Expert: spend spare cards on development cards when that doesn't eat
    // into what the goal needs.
    if ((sk.expert || st.spareDev) && !g.devDeck.empty() && canAfford(g, p, g.rules.costDev)) {
        bool spare = true;
        for (int r = 0; r < kNumRes; ++r)
            if (g.rules.costDev[r] > 0 && P.res[r] - g.rules.costDev[r] < std::min(P.res[r], cost[r])) spare = false;
        if (spare) return act(Act::BuyDev, p);
    }

    // Trade toward the goal.
    if (canTrade(g, p) && goal != Goal::None) {
        Hand m = missingFor(P.res, cost);
        int missing = total(m);
        if (missing > 0) {
            int units = 0;
            for (int r = 0; r < kNumRes; ++r) {
                int surplus = P.res[r] - cost[r];
                if (surplus > 0) units += surplus / bankRatio(g, p, r);
            }
            bool overLimit = total(P.res) > g.rules.handLimit;
            // Late on (no development cards left), trade toward the goal a card at a time too.
            bool partial = units > 0 && g.devDeck.empty();
            if ((units >= missing || overLimit || partial) && (sk.bankTrades || overLimit) &&
                countThisTurn(g, p, Act::BankTrade) < 6) {
                int give = -1, giveSurplus = 0;
                for (int r = 0; r < kNumRes; ++r) {
                    int ratio = bankRatio(g, p, r);
                    int surplus = P.res[r] - cost[r];
                    if (surplus >= ratio && surplus > giveSurplus) {
                        give = r;
                        giveSurplus = surplus;
                    }
                }
                int take = -1;
                for (int r = 0; r < kNumRes && take < 0; ++r)
                    if (m[r] > 0 && g.bank[r] > 0) take = r;
                if (give >= 0 && take >= 0) return act(Act::BankTrade, p, give, take);
            }
            // Ask the table: one spare card for one missing card.
            // A later try is always a different offer: never the same terms
            // again in one turn (the table has just turned those down).
            if (missing <= 2 && g.offersThisTurn < maxOffers(g, p)) {
                unsigned mask = 0;
                for (int q = 0; q < nPlayers(g); ++q)
                    if (q != p && !(leaderGuard(g, p) && publicVp(g, q) >= g.rules.vpToWin - leaderGuard(g, p)))
                        mask |= 1u << q;
                // Spare cards, the biggest surplus first; missing cards in resource order.
                std::vector<int> gives, takes;
                for (int r = 0; r < kNumRes; ++r)
                    if (P.res[r] - cost[r] > 0) gives.push_back(r);
                std::stable_sort(gives.begin(), gives.end(),
                                 [&](int a, int b) { return P.res[a] - cost[a] > P.res[b] - cost[b]; });
                for (int r = 0; r < kNumRes; ++r)
                    if (m[r] > 0) takes.push_back(r);
                for (int give : gives)
                    for (int take : takes) {
                        if (give == take) continue;
                        const int surplus = P.res[give] - cost[give];
                        // An expert sweetens the deal on a later try when it has plenty.
                        const bool sweet = sk.expert && g.offersThisTurn >= 1 && surplus >= 3;
                        for (int amount : {sweet ? 2 : 1, sweet ? 1 : 0}) {
                            if (amount == 0) continue;
                            Action x = act(Act::Offer, p);
                            x.h1[give] = amount;
                            x.h2[take] = 1;
                            x.a = static_cast<int>(mask);
                            if (!offeredThisTurn(g, p, x.h1, x.h2) && isLegal(g, x)) return x;
                        }
                    }
            }
        }
    }

    // Spend down a big hand rather than lose half of it to a 7.
    if (total(P.res) > g.rules.handLimit - st.spendEarly) {
        if (canAfford(g, p, g.rules.costDev) && !g.devDeck.empty()) return act(Act::BuyDev, p);
        if (canAfford(g, p, g.rules.costRoad) && P.roadsLeft > 0) {
            int e = roadTowardBestSpot(g, p, 6);
            if (e < 0) {
                auto spots = legalRoadSpots(g, p);
                if (!spots.empty()) e = spots[0];
            }
            if (e >= 0) return act(Act::PlaceRoad, p, e);
        }
    }
    // Nothing left to build at all: hoarding only empties the bank (and starves
    // everyone else), so trade the biggest pile back to the bank instead.
    if (goal == Goal::None && total(P.res) > 4 && canTrade(g, p) && countThisTurn(g, p, Act::BankTrade) < 6) {
        int give = -1, take = -1;
        for (int r = 0; r < kNumRes; ++r) {
            if (P.res[r] >= bankRatio(g, p, r) && (give < 0 || P.res[r] > P.res[give])) give = r;
        }
        for (int r = 0; r < kNumRes; ++r)
            if (r != give && g.bank[r] > 0 && (take < 0 || g.bank[r] > g.bank[take])) take = r;
        if (give >= 0 && take >= 0) {
            Action x = act(Act::BankTrade, p, give, take);
            if (isLegal(g, x)) return x;
        }
    }
    return act(Act::EndTurn, p);
}

} // namespace

bool aiPropose(const Game& g, int p, Action& out) {
    if (g.phase != Phase::Main || g.offer.active || p == g.current || !g.players[p].ai) return false;
    if (maxOffers(g, p) == 0 || g.proposalsThisTurn[p] >= style(g, p).proposals) return false; // one a turn is plenty
    if (leaderGuard(g, p) && publicVp(g, g.current) >= g.rules.vpToWin - leaderGuard(g, p)) return false;
    const Player& P = g.players[p];
    Hand cost{};
    chooseGoal(g, p, cost);
    Hand m = missingFor(P.res, cost);
    int missing = total(m);
    if (missing == 0 || missing > 2) return false;
    int give = -1, spare = 0;
    for (int r = 0; r < kNumRes; ++r)
        if (P.res[r] - cost[r] > spare && m[r] == 0) {
            give = r;
            spare = P.res[r] - cost[r];
        }
    int take = -1;
    for (int r = 0; r < kNumRes && take < 0; ++r)
        if (m[r] > 0) take = r;
    if (give < 0 || take < 0) return false;
    out = act(Act::Offer, p, static_cast<int>(1u << g.current));
    out.h1[give] = 1;
    out.h2[take] = 1;
    return isLegal(g, out);
}

bool aiProposalToCurrent(const Game& g, Action& out) {
    const int n = nPlayers(g);
    for (int k = 1; k < n; ++k)
        if (aiPropose(g, (g.current + k) % n, out)) return true;
    return false;
}

const char* aiStyleName(int style) { return (style >= 0 && style < kAiStyles) ? kStyles[style].name : "?"; }

const char* aiLevelName(int level) {
    static const char* n[kAiLevels] = {"Beginner", "Easy", "Normal", "Hard", "Expert"};
    return (level >= 0 && level < kAiLevels) ? n[level] : "?";
}

int aiRoadToward(const Game& g, int p) { return roadTowardBestSpot(g, p); }

int aiStyleResPercent(const Game& g, int p, int r) {
    if (!g.players[p].ai || r < 0 || r >= kNumRes) return 100;
    return static_cast<int>(std::lround(style(g, p).res[r] * 100.0f));
}

float vertexValue(const Game& g, int p, int v) {
    auto prod = production(g, p);
    auto sc = scarcity(g);
    const bool ai = g.players[p].ai;
    const Style* st = ai ? &style(g, p) : nullptr; // the hints shown to people use no style
    // Numbers it already collects on: a second place on the same number pays
    // out on the same rolls, so one cold number stalls both.
    const float same = ai ? kSkills[g.players[p].aiLevel].sameNumber : 0.0f;
    unsigned have = 0;
    if (same > 0)
        for (size_t u = 0; u < g.board.verts.size(); ++u)
            if (g.vertOwner[u] == p)
                for (int h : g.board.verts[u].hexes) have |= 1u << g.board.hexes[h].number;
    float s = 0;
    for (int h : g.board.verts[v].hexes) {
        const Hex& hx = g.board.hexes[h];
        int r = terrainResource(hx.terrain);
        if (r < 0) continue;
        float w = static_cast<float>(pips(hx.number)) * (0.7f + 0.3f * sc[r]);
        if (same > 0) {
            if (have & (1u << hx.number)) w *= 1.0f - same;
            have |= 1u << hx.number;
        }
        if (h == g.robberHex) w *= 0.5f;
        if (prod[r] == 0) w += 2.0f + (st ? st->variety : 0.0f); // a resource we don't get yet
        if (ai && (r == int(Res::Ore) || r == int(Res::Grain))) w *= kSkills[g.players[p].aiLevel].cityRes;
        if (st) w *= st->res[r];
        s += w;
    }
    int hb = g.board.verts[v].harbor;
    const bool expert = ai && g.players[p].aiLevel == kAiLevels - 1;
    const float hw = st ? st->harbor : 1.0f;
    if (hb == kHarborAny) s += (expert ? 2.0f : 1.5f) * hw;
    else if (hb >= 0) s += (expert ? 0.45f : 0.25f) * prod[hb] * hw;
    return s;
}

Action aiChoose(const Game& g, int p) {
    const Player& P = g.players[p];
    if (g.offer.active) {
        auto w = wants(g, p);
        auto worth = [&](const Hand& h) {
            float v = 0;
            for (int r = 0; r < kNumRes; ++r) v += w[r] * static_cast<float>(h[r]);
            return v;
        };
        if (p == g.offer.from) {
            for (int q = 0; q < nPlayers(g); ++q)
                if (g.offer.reply[q] == 1) return act(Act::ConfirmTrade, p, q);
            // Otherwise the best counter-offer that is still a good deal.
            int best = -1;
            float bestGain = acceptMargin(g, p);
            for (int q = 0; q < nPlayers(g); ++q) {
                if (g.offer.reply[q] != 2) continue;
                Action x = act(Act::ConfirmTrade, p, q, 1);
                float gain = worth(g.offer.counterGive[q]) - worth(g.offer.counterWant[q]);
                if (gain > bestGain && isLegal(g, x)) {
                    best = q;
                    bestGain = gain;
                }
            }
            if (best >= 0) return act(Act::ConfirmTrade, p, best, 1);
            return act(Act::CancelOffer, p);
        }
        // Judge an offer made to us. An Expert also asks more of a player who
        // is ahead of it on points: it won't help a rival along cheaply.
        float margin = acceptMargin(g, p);
        if (skill(g, p).expert) margin += 0.1f * static_cast<float>(std::max(0, publicVp(g, g.offer.from) - publicVp(g, p)));
        bool trusted = leaderGuard(g, p) == 0 || publicVp(g, g.offer.from) < g.rules.vpToWin - leaderGuard(g, p);
        if (trusted && covers(P.res, g.offer.want) && worth(g.offer.give) > worth(g.offer.want) + margin)
            return act(Act::Respond, p, 1);
        // Easy and up may counter: the cards asked for, in return for the one we want most instead.
        if (trusted && maxOffers(g, p) > 0 && covers(P.res, g.offer.want)) {
            int ask = -1;
            for (int r = 0; r < kNumRes; ++r)
                if (g.offer.want[r] == 0 && g.offer.give[r] == 0 && (ask < 0 || w[r] > w[ask])) ask = r;
            if (ask >= 0 && w[ask] > worth(g.offer.want) + margin) {
                Action x = act(Act::Respond, p, 2);
                x.h1 = g.offer.want;
                x.h2[ask] = 1;
                if (isLegal(g, x)) return x;
            }
        }
        return act(Act::Respond, p, 0);
    }

    switch (g.phase) {
    case Phase::SetupSettlement: return act(Act::PlaceSettlement, p, bestSettlementSpot(g, p));
    case Phase::SetupRoad: {
        int best = -1;
        float bs = -1;
        for (int e : g.board.verts[g.setupVertex].edges) {
            if (!canPlaceRoad(g, p, e)) continue;
            int w = g.board.otherEnd(e, g.setupVertex);
            float s = 0;
            for (int x : g.board.verts[w].adj)
                if (x != g.setupVertex && emptyAndSpaced(g, x)) s = std::max(s, vertexValue(g, p, x));
            s += skill(g, p).noise * jitter(g, p, 4000 + static_cast<std::uint64_t>(e));
            if (s > bs) {
                bs = s;
                best = e;
            }
        }
        return act(Act::PlaceRoad, p, best);
    }
    case Phase::PreRoll:
        if (canPlayDev(g, p, Dev::Knight) && robberOnMe(g, p)) return act(Act::PlayKnight, p);
        return act(Act::Roll, p);
    case Phase::Discard: {
        Action x = act(Act::Discard, p);
        discardChoice(g, p, x.h1);
        return x;
    }
    case Phase::MoveRobber: return act(Act::MoveRobber, p, robberTarget(g, p));
    case Phase::Steal: {
        int best = g.stealCandidates.empty() ? -1 : g.stealCandidates[0];
        float bs = -1;
        for (int q : g.stealCandidates) {
            float s = static_cast<float>(total(g.players[q].res)) +
                      (2.0f + 4.0f * style(g, p).robberLead) * static_cast<float>(publicVp(g, q));
            if (s > bs) {
                bs = s;
                best = q;
            }
        }
        return act(Act::Steal, p, best);
    }
    case Phase::RoadBuilding: {
        int e = roadTowardBestSpot(g, p, 6);
        if (e < 0) {
            auto spots = legalRoadSpots(g, p);
            if (!spots.empty()) e = spots[0];
        }
        return act(Act::PlaceRoad, p, e);
    }
    case Phase::Main: return mainTurn(g, p);
    case Phase::GameOver: break;
    }
    return act(Act::EndTurn, p);
}

} // namespace pio
