#include "core/game.hpp"

#include <algorithm>

namespace pio {

namespace {

void emit(Game& g, Ev k, int p = -1, int q = -1, int a = 0, int b = 0, Hand h = {}, Hand h2 = {}) {
    Event e;
    e.kind = k;
    e.p = p;
    e.q = q;
    e.a = a;
    e.b = b;
    e.h = h;
    e.h2 = h2;
    g.events.push_back(e);
}

bool validHand(const Hand& h) {
    for (int v : h)
        if (v < 0) return false;
    return true;
}

bool validRes(int r) { return r >= 0 && r < kNumRes; }

int nPlayers(const Game& g) { return static_cast<int>(g.players.size()); }

bool ownsHarborOrRoadAt(const Game& g, int p, int v) {
    for (int e : g.board.verts[v].edges)
        if (g.edgeOwner[e] == p) return true;
    return false;
}

// `extra` is an edge counted as p's (to test a road before building it), or -1.
int longestFrom(const Game& g, int p, int v, std::vector<char>& used, bool start, int extra) {
    // A road can end at an opponent's building but not pass through it.
    if (!start && g.vertOwner[v] >= 0 && g.vertOwner[v] != p) return 0;
    int best = 0;
    for (int e : g.board.verts[v].edges) {
        if ((g.edgeOwner[e] != p && e != extra) || used[e]) continue;
        used[e] = 1;
        best = std::max(best, 1 + longestFrom(g, p, g.board.otherEnd(e, v), used, false, extra));
        used[e] = 0;
    }
    return best;
}

void updateLongestRoad(Game& g) {
    int n = nPlayers(g);
    int M = 0;
    for (int p = 0; p < n; ++p) {
        g.players[p].roadLength = longestRoad(g, p);
        M = std::max(M, g.players[p].roadLength);
    }
    int h = g.longestRoadOwner;
    int next = h;
    if (h >= 0 && g.players[h].roadLength >= g.rules.longestRoadMin && g.players[h].roadLength == M) {
        next = h; // ties keep the title
    } else {
        // The title moves to the single longest road of the minimum length, or
        // is set aside when nobody qualifies or several players tie.
        int count = 0, who = -1;
        for (int p = 0; p < n; ++p)
            if (g.players[p].roadLength == M) {
                ++count;
                who = p;
            }
        next = (M >= g.rules.longestRoadMin && count == 1) ? who : -1;
    }
    if (next != h) {
        g.longestRoadOwner = next;
        emit(g, Ev::LongestRoad, next, -1, next >= 0 ? g.players[next].roadLength : 0);
    }
}

void checkWin(Game& g) {
    if (g.phase == Phase::GameOver || g.turn == 0) return;
    int p = g.current;
    int vp = totalVp(g, p);
    if (vp >= g.rules.vpToWin) {
        g.winner = p;
        g.phase = Phase::GameOver;
        g.offer = TradeOffer{};
        emit(g, Ev::Won, p, -1, vp);
    }
}

// Could anyone still gain a point? If not (no development cards left, no
// legal road, settlement or city for anyone, no Ranger in any hand), the game
// can never be won, which happens on a crowded island with a high target.
// Could p reach somewhere to build a settlement with the roads they have left?
bool canReachSettlement(const Game& g, int p) {
    const Player& P = g.players[p];
    if (P.settlementsLeft <= 0) return false;
    if (!legalSettlementSpots(g, p).empty()) return true;
    auto spaced = [&](int v) {
        if (g.vertOwner[v] >= 0) return false;
        for (int w : g.board.verts[v].adj)
            if (g.vertOwner[w] >= 0) return false;
        return true;
    };
    // Breadth-first along empty paths from p's network, never through another player's building.
    std::vector<int> dist(g.board.verts.size(), -1), frontier;
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        if (g.vertOwner[v] >= 0 && g.vertOwner[v] != p) continue;
        bool mine = g.vertOwner[v] == p;
        for (int e : g.board.verts[v].edges) mine = mine || g.edgeOwner[e] == p;
        if (mine) {
            dist[v] = 0;
            frontier.push_back(static_cast<int>(v));
        }
    }
    for (int step = 1; step <= P.roadsLeft && !frontier.empty(); ++step) {
        std::vector<int> next;
        for (int v : frontier)
            for (int e : g.board.verts[v].edges) {
                if (g.edgeOwner[e] >= 0) continue;
                int w = g.board.otherEnd(e, v);
                if (dist[w] >= 0) continue;
                dist[w] = step;
                if (spaced(w)) return true;
                if (g.vertOwner[w] < 0) next.push_back(w);
            }
        frontier = std::move(next);
    }
    return false;
}

// Could p, by laying the roads they have left, make a continuous road longer
// than `beat` (and at least the minimum for the title)? An exact search over
// routes made of p's roads and empty paths, using at most roadsLeft empty
// ones, never passing another player's building. New roads joining two of
// p's stretches count, so this is not just "longest road + roads left". The
// search has a step budget; if it runs out the answer is "yes" (no draw).
bool canOutRoad(const Game& g, int p, int beat) {
    const Player& P = g.players[p];
    const int need = std::max(beat + 1, g.rules.longestRoadMin);
    if (P.roadsLeft <= 0) return P.roadLength >= need;
    std::vector<char> used(g.board.edges.size(), 0);
    long budget = 2000000;
    // len: paths so far; fresh: new roads used; linked: the route touches p's network.
    auto dfs = [&](auto&& self, int v, int len, int fresh, bool linked, bool first) -> bool {
        if (--budget < 0) return true;
        if (len >= need && linked) return true;
        if (!first && g.vertOwner[v] >= 0 && g.vertOwner[v] != p) return false; // can't pass through
        for (int e : g.board.verts[v].edges) {
            if (used[e]) continue;
            int owner = g.edgeOwner[e];
            if (owner >= 0 && owner != p) continue;
            bool isNew = owner < 0;
            if (isNew && fresh >= P.roadsLeft) continue;
            int w = g.board.otherEnd(e, v);
            used[e] = 1;
            bool ok = self(self, w, len + 1, fresh + (isNew ? 1 : 0), linked || !isNew || g.vertOwner[w] == p, false);
            used[e] = 0;
            if (ok) return true;
        }
        return false;
    };
    for (size_t v = 0; v < g.board.verts.size(); ++v)
        if (dfs(dfs, static_cast<int>(v), 0, 0, g.vertOwner[v] == p, true)) return true;
    return false;
}

bool anyoneCanScore(const Game& g) {
    if (!g.devDeck.empty()) return true;
    int longest = 0;
    for (const Player& P : g.players) longest = std::max(longest, P.roadLength);
    for (int p = 0; p < nPlayers(g); ++p) {
        const Player& P = g.players[p];
        if (P.dev[static_cast<int>(Dev::Knight)] > 0) return true;
        if (canReachSettlement(g, p)) return true;
        // More roads could still take the Longest Trail from whoever has it.
        if (g.longestRoadOwner != p && canOutRoad(g, p, longest)) return true;
        if (P.citiesLeft > 0)
            for (size_t v = 0; v < g.vertOwner.size(); ++v)
                if (g.vertOwner[v] == p && g.vertLevel[v] == 1) return true;
    }
    return false;
}

// Then the game is a draw (no winner).
void endInDraw(Game& g) {
    g.winner = -1;
    g.phase = Phase::GameOver;
    g.offer = TradeOffer{};
    emit(g, Ev::Draw);
}

void produce(Game& g, int roll) {
    int n = nPlayers(g);
    std::vector<Hand> gain(static_cast<size_t>(n), Hand{});
    for (size_t hi = 0; hi < g.board.hexes.size(); ++hi) {
        const Hex& h = g.board.hexes[hi];
        if (h.number != roll || static_cast<int>(hi) == g.robberHex) continue;
        int r = terrainResource(h.terrain);
        if (r < 0) continue;
        for (int v : h.verts)
            if (g.vertOwner[v] >= 0) gain[static_cast<size_t>(g.vertOwner[v])][r] += g.vertLevel[v];
    }
    for (int r = 0; r < kNumRes; ++r) {
        int demand = 0, claimants = 0, who = -1;
        for (int p = 0; p < n; ++p)
            if (gain[p][r] > 0) {
                demand += gain[p][r];
                ++claimants;
                who = p;
            }
        if (demand == 0 || demand <= g.bank[r]) continue;
        if (claimants == 1) {
            gain[who][r] = g.bank[r]; // one player short: they get what is left
        } else {
            for (int p = 0; p < n; ++p) gain[p][r] = 0;
            emit(g, Ev::Shortage, -1, -1, r);
        }
    }
    for (int p = 0; p < n; ++p) {
        if (total(gain[p]) == 0) continue;
        add(g.players[p].res, gain[p]);
        sub(g.bank, gain[p]);
        emit(g, Ev::Produced, p, -1, 0, 0, gain[p]);
    }
}

void doSteal(Game& g, int p, int victim) {
    Player& V = g.players[victim];
    int t = total(V.res);
    if (t == 0) {
        emit(g, Ev::StoleNothing, p, victim);
        return;
    }
    int pick = g.rng.below(t);
    for (int r = 0; r < kNumRes; ++r) {
        if (pick < V.res[r]) {
            V.res[r]--;
            g.players[p].res[r]++;
            emit(g, Ev::Stole, p, victim, r);
            return;
        }
        pick -= V.res[r];
    }
}

void startTurn(Game& g, int p) {
    g.current = p;
    g.phase = Phase::PreRoll;
    g.devPlayed = false;
    g.builtThisTurn = false;
    g.offersThisTurn = 0;
    g.proposalsThisTurn.fill(0);
    g.freeRoads = 0;
    ++g.turn;
    emit(g, Ev::TurnStart, p);
    checkWin(g); // points gained off-turn count from the start of your turn
    if (g.phase != Phase::GameOver && !anyoneCanScore(g)) endInDraw(g);
}

bool anyLegalRoad(const Game& g, int p) {
    for (size_t e = 0; e < g.board.edges.size(); ++e)
        if (canPlaceRoad(g, p, static_cast<int>(e))) return true;
    return false;
}

// Offer terms: something each way, no swapping a resource for itself, and the
// cards to give are in hand.
bool tradeTermsOk(const Player& P, const Hand& give, const Hand& want) {
    if (total(give) == 0 || total(want) == 0 || !covers(P.res, give)) return false;
    for (int r = 0; r < kNumRes; ++r)
        if (give[r] > 0 && want[r] > 0) return false;
    return true;
}

bool inTurnAction(const Game& g, const Action& a) {
    return a.player == g.current && !g.offer.active && g.phase == Phase::Main;
}

bool legal(const Game& g, const Action& a) {
    const int n = nPlayers(g);
    if (a.player < 0 || a.player >= n) return false;
    if (g.phase == Phase::GameOver) return false;
    if (!validHand(a.h1) || !validHand(a.h2)) return false;
    const int p = a.player;
    const Player& P = g.players[p];

    // During an open offer, only replies, the confirmation and cancelling.
    if (g.offer.active) {
        switch (a.type) {
        case Act::Respond:
            if (p == g.offer.from || !(g.offer.targets & (1u << p)) || g.offer.reply[p] != 0) return false;
            if (a.a == 1) return covers(P.res, g.offer.want);
            if (a.a == 2) // a counter-offer: other terms, under the same rules as an offer
                return tradeTermsOk(P, a.h1, a.h2) && !(a.h1 == g.offer.want && a.h2 == g.offer.give);
            return a.a == 0;
        case Act::ConfirmTrade:
            if (p != g.offer.from || a.a < 0 || a.a >= n) return false;
            if (a.b == 1) // take up a counter-offer
                return g.offer.reply[a.a] == 2 && covers(P.res, g.offer.counterWant[a.a]) &&
                       covers(g.players[a.a].res, g.offer.counterGive[a.a]);
            if (g.offer.reply[a.a] != 1) return false;
            return covers(P.res, g.offer.give) && covers(g.players[a.a].res, g.offer.want);
        case Act::CancelOffer: return p == g.offer.from;
        default: return false;
        }
    }

    switch (a.type) {
    case Act::PlaceSettlement:
        if (a.a < 0 || a.a >= static_cast<int>(g.board.verts.size())) return false;
        if (g.phase == Phase::SetupSettlement)
            return p == g.setupOrder[g.setupStep] && canPlaceSettlement(g, p, a.a);
        return inTurnAction(g, a) && canAfford(g, p, g.rules.costSettlement) && canPlaceSettlement(g, p, a.a);
    case Act::PlaceRoad:
        if (a.a < 0 || a.a >= static_cast<int>(g.board.edges.size())) return false;
        if (g.phase == Phase::SetupRoad) return p == g.setupOrder[g.setupStep] && canPlaceRoad(g, p, a.a);
        if (g.phase == Phase::RoadBuilding) return p == g.current && canPlaceRoad(g, p, a.a);
        return inTurnAction(g, a) && canAfford(g, p, g.rules.costRoad) && canPlaceRoad(g, p, a.a);
    case Act::BuildCity:
        if (a.a < 0 || a.a >= static_cast<int>(g.board.verts.size())) return false;
        return inTurnAction(g, a) && canAfford(g, p, g.rules.costCity) && canBuildCity(g, p, a.a);
    case Act::Roll: return p == g.current && g.phase == Phase::PreRoll;
    case Act::Discard:
        return g.phase == Phase::Discard && g.discardOwed[p] > 0 && total(a.h1) == g.discardOwed[p] &&
               covers(P.res, a.h1);
    case Act::MoveRobber:
        return p == g.current && g.phase == Phase::MoveRobber && a.a >= 0 &&
               a.a < static_cast<int>(g.board.hexes.size()) && a.a != g.robberHex &&
               g.board.hexes[a.a].terrain != Terrain::Sea;
    case Act::Steal:
        return p == g.current && g.phase == Phase::Steal &&
               std::find(g.stealCandidates.begin(), g.stealCandidates.end(), a.a) != g.stealCandidates.end();
    case Act::BuyDev: return inTurnAction(g, a) && !g.devDeck.empty() && canAfford(g, p, g.rules.costDev);
    case Act::PlayKnight: return canPlayDev(g, p, Dev::Knight);
    case Act::PlayRoadBuilding: return canPlayDev(g, p, Dev::RoadBuilding) && P.roadsLeft > 0 && anyLegalRoad(g, p);
    case Act::PlayPlenty:
        if (!canPlayDev(g, p, Dev::Plenty) || !validRes(a.a) || !validRes(a.b)) return false;
        if (a.a == a.b) return g.bank[a.a] >= 2;
        return g.bank[a.a] >= 1 && g.bank[a.b] >= 1;
    case Act::PlayMonopoly: return canPlayDev(g, p, Dev::Monopoly) && validRes(a.a);
    case Act::BankTrade:
        return inTurnAction(g, a) && canTrade(g, p) && validRes(a.a) && validRes(a.b) && a.a != a.b &&
               P.res[a.a] >= bankRatio(g, p, a.a) && g.bank[a.b] >= 1;
    case Act::Offer: {
        if (g.phase != Phase::Main || !canTrade(g, g.current) || !tradeTermsOk(P, a.h1, a.h2)) return false;
        unsigned mask = static_cast<unsigned>(a.a) & ((1u << n) - 1) & ~(1u << p);
        if (p == g.current) return a.a > 0 && mask != 0;
        // A proposal to the player on turn (others may only trade with them).
        return static_cast<unsigned>(a.a) == (1u << g.current) &&
               g.proposalsThisTurn[p] < g.rules.proposalsPerTurn;
    }
    case Act::EndTurn: return p == g.current && g.phase == Phase::Main;
    default: return false;
    }
}

} // namespace

// ---------------------------------------------------------------- queries ---

bool canAfford(const Game& g, int p, const Hand& cost) { return covers(g.players[p].res, cost); }

bool canPlaceSettlement(const Game& g, int p, int v) {
    const Player& P = g.players[p];
    if (P.settlementsLeft <= 0 || g.vertOwner[v] >= 0) return false;
    for (int w : g.board.verts[v].adj)
        if (g.vertOwner[w] >= 0) return false; // the distance rule
    if (g.phase == Phase::SetupSettlement) return true;
    return ownsHarborOrRoadAt(g, p, v);
}

bool canPlaceRoad(const Game& g, int p, int e) {
    if (g.edgeOwner[e] >= 0 || g.players[p].roadsLeft <= 0) return false;
    const Edge& E = g.board.edges[e];
    if (g.phase == Phase::SetupRoad) return E.v[0] == g.setupVertex || E.v[1] == g.setupVertex;
    for (int v : E.v) {
        if (g.vertOwner[v] == p) return true;
        if (g.vertOwner[v] >= 0) continue; // can't build past an opponent's building
        for (int f : g.board.verts[v].edges)
            if (f != e && g.edgeOwner[f] == p) return true;
    }
    return false;
}

bool canBuildCity(const Game& g, int p, int v) {
    return g.players[p].citiesLeft > 0 && g.vertOwner[v] == p && g.vertLevel[v] == 1;
}

bool canTrade(const Game& g, int p) {
    if (p != g.current || g.phase != Phase::Main) return false;
    return g.rules.combinedTradeBuild || !g.builtThisTurn;
}

bool canPlayDev(const Game& g, int p, Dev d) {
    if (d == Dev::VictoryPoint) return false; // counted automatically
    if (p != g.current || g.devPlayed || g.offer.active) return false;
    if (g.phase != Phase::PreRoll && g.phase != Phase::Main) return false;
    const Player& P = g.players[p];
    return P.dev[int(d)] - P.devNew[int(d)] > 0;
}

int bankRatio(const Game& g, int p, int res) {
    int best = 4;
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        if (g.vertOwner[v] != p) continue;
        int h = g.board.verts[v].harbor;
        if (h == kHarborAny) best = std::min(best, 3);
        else if (h == res) best = 2;
    }
    return best;
}

int publicVp(const Game& g, int p) {
    int vp = 0;
    for (size_t v = 0; v < g.vertOwner.size(); ++v)
        if (g.vertOwner[v] == p) vp += g.vertLevel[v];
    if (g.longestRoadOwner == p) vp += g.rules.bonusVp;
    if (g.largestArmyOwner == p) vp += g.rules.bonusVp;
    return vp;
}

int totalVp(const Game& g, int p) { return publicVp(g, p) + g.players[p].dev[int(Dev::VictoryPoint)]; }

int longestRoad(const Game& g, int p, int extraEdge) {
    std::vector<char> used(g.board.edges.size(), 0);
    int best = 0;
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        bool touches = false;
        for (int e : g.board.verts[v].edges)
            if (g.edgeOwner[e] == p || e == extraEdge) touches = true;
        if (touches) best = std::max(best, longestFrom(g, p, static_cast<int>(v), used, true, extraEdge));
    }
    return best;
}

std::vector<int> longestRoadEdges(const Game& g, int p) {
    std::vector<char> used(g.board.edges.size(), 0);
    std::vector<int> path, best;
    // The same walk as longestFrom(), remembering the route.
    auto walk = [&](auto&& self, int v, bool start) -> void {
        if (path.size() > best.size()) best = path;
        if (!start && g.vertOwner[v] >= 0 && g.vertOwner[v] != p) return; // another player's building
        for (int e : g.board.verts[v].edges) {
            if (g.edgeOwner[e] != p || used[e]) continue;
            used[e] = 1;
            path.push_back(e);
            self(self, g.board.otherEnd(e, v), false);
            path.pop_back();
            used[e] = 0;
        }
    };
    for (size_t v = 0; v < g.board.verts.size(); ++v) walk(walk, static_cast<int>(v), true);
    return best;
}

std::vector<int> robberVictims(const Game& g, int p, int hex) {
    std::vector<int> out;
    for (int v : g.board.hexes[hex].verts) {
        int o = g.vertOwner[v];
        if (o >= 0 && o != p && total(g.players[o].res) > 0 && std::find(out.begin(), out.end(), o) == out.end())
            out.push_back(o);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<int> legalSettlementSpots(const Game& g, int p) {
    std::vector<int> out;
    for (size_t v = 0; v < g.board.verts.size(); ++v)
        if (canPlaceSettlement(g, p, static_cast<int>(v))) out.push_back(static_cast<int>(v));
    return out;
}

std::vector<int> legalCitySpots(const Game& g, int p) {
    std::vector<int> out;
    for (size_t v = 0; v < g.board.verts.size(); ++v)
        if (canBuildCity(g, p, static_cast<int>(v))) out.push_back(static_cast<int>(v));
    return out;
}

std::vector<int> legalRoadSpots(const Game& g, int p) {
    std::vector<int> out;
    for (size_t e = 0; e < g.board.edges.size(); ++e)
        if (canPlaceRoad(g, p, static_cast<int>(e))) out.push_back(static_cast<int>(e));
    return out;
}

std::vector<int> waitingOn(const Game& g) {
    std::vector<int> out;
    const int n = nPlayers(g);
    switch (g.phase) {
    case Phase::GameOver: return out;
    case Phase::SetupSettlement:
    case Phase::SetupRoad: out.push_back(g.setupOrder[g.setupStep]); return out;
    case Phase::Discard:
        for (int p = 0; p < n; ++p)
            if (g.discardOwed[p] > 0) out.push_back(p);
        return out;
    default: break;
    }
    if (g.offer.active) {
        for (int p = 0; p < n; ++p)
            if ((g.offer.targets & (1u << p)) && g.offer.reply[p] == 0) out.push_back(p);
        if (out.empty()) out.push_back(g.offer.from);
        return out;
    }
    out.push_back(g.current);
    return out;
}

bool isLegal(const Game& g, const Action& a) { return legal(g, a); }

// ------------------------------------------------------------------ setup ---

Game newGame(const std::vector<PlayerSetup>& setup, std::uint64_t seed, const RuleSet& rules,
             const BoardLayout& layout) {
    Game g;
    g.rules = rules;
    g.seed = seed;
    g.rng.reseed(seed);
    if (rules.boardSetup == 2 && presetMapCount() > 0) {
        int count = presetMapCount();
        int i = rules.presetMap >= 0 ? rules.presetMap % count : static_cast<int>(seed % static_cast<std::uint64_t>(count));
        g.rules.presetMap = i;
        g.board = presetBoard(i);
    } else if (rules.boardSetup >= 1) {
        g.rules.boardSetup = 1;
        g.board = generateBoardSpiral(layout, g.rng);
    } else {
        g.board = generateBoard(layout, g.rng);
    }
    if (g.rules.boardSetup != 2) g.rules.beginnerStart = false;
    g.vertOwner.assign(g.board.verts.size(), -1);
    g.vertLevel.assign(g.board.verts.size(), 0);
    g.edgeOwner.assign(g.board.edges.size(), -1);
    g.bank.fill(rules.bankPerResource);
    g.robberHex = g.board.desertHex;
    for (int d = 0; d < kNumDev; ++d)
        for (int i = 0; i < rules.devDeck[d]; ++i) g.devDeck.push_back(static_cast<Dev>(d));
    g.rng.shuffle(g.devDeck);
    // Hidden play styles are dealt like cards, so no two computer players at
    // the table share one. From the seed, but not from the game's dice: the
    // board and rolls stay as they were.
    int styleDeck[kAiStyles];
    for (int i = 0; i < kAiStyles; ++i) styleDeck[i] = i;
    {
        std::uint64_t z = seed ^ 0xA5A5A5A55A5A5A5Aull;
        for (int i = kAiStyles - 1; i > 0; --i) {
            z += 0x9E3779B97F4A7C15ull;
            std::uint64_t x = z;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
            x ^= x >> 31;
            std::swap(styleDeck[i], styleDeck[x % static_cast<std::uint64_t>(i + 1)]);
        }
    }
    int stylesDealt = 0;
    for (const PlayerSetup& s : setup) {
        Player P;
        P.name = s.name;
        P.ai = s.ai;
        P.aiLevel = s.aiLevel < 0 ? 0 : s.aiLevel >= kAiLevels ? kAiLevels - 1 : s.aiLevel;
        if (rules.aiStyles && s.ai) P.aiStyle = styleDeck[stylesDealt++ % kAiStyles];
        P.settlementsLeft = rules.maxSettlements;
        P.citiesLeft = rules.maxCities;
        P.roadsLeft = rules.maxRoads;
        g.players.push_back(P);
    }
    const int n = nPlayers(g);

    // Everyone rolls; the highest starts. Ties roll again among themselves.
    std::vector<int> rolling;
    for (int p = 0; p < n; ++p) rolling.push_back(p);
    while (rolling.size() > 1) {
        int best = 0;
        std::vector<int> rolls;
        for (int p : rolling) {
            const int d1 = g.rng.die();
            const int r = d1 + g.rng.die();
            rolls.push_back(r);
            emit(g, Ev::FirstPlayerRoll, p, -1, r, d1); // (the first die too, for showing the roll)
            best = std::max(best, r);
        }
        std::vector<int> top;
        for (size_t i = 0; i < rolling.size(); ++i)
            if (rolls[i] == best) top.push_back(rolling[i]);
        rolling = top;
        if (rolling.size() > 1) emit(g, Ev::FirstPlayerTie, -1, -1, static_cast<int>(rolling.size()));
    }
    g.firstPlayer = rolling.empty() ? 0 : rolling[0];
    emit(g, Ev::FirstPlayer, g.firstPlayer);

    for (int i = 0; i < n; ++i) g.setupOrder.push_back((g.firstPlayer + i) % n);
    for (int i = n - 1; i >= 0; --i) g.setupOrder.push_back((g.firstPlayer + i) % n);
    g.current = g.firstPlayer;
    g.phase = Phase::SetupSettlement;

    // Beginner start: the preset's settlements and roads are already placed
    // (seat by seat) and the second settlement
    // of each collects its starting resources.
    if (g.rules.beginnerStart) {
        for (int p = 0; p < n && p < 4; ++p) {
            Player& P = g.players[p];
            for (int which = 0; which < 2; ++which) {
                PresetStart s = presetStart(g.rules.presetMap, p, which);
                g.vertOwner[s.vertex] = p;
                g.vertLevel[s.vertex] = 1;
                P.settlementsLeft--;
                g.edgeOwner[s.edge] = p;
                P.roadsLeft--;
                if (which == 1) {
                    Hand gain{};
                    for (int h : g.board.verts[s.vertex].hexes) {
                        int r = terrainResource(g.board.hexes[h].terrain);
                        if (r >= 0 && g.bank[r] > gain[r]) gain[r]++;
                    }
                    add(P.res, gain);
                    sub(g.bank, gain);
                }
            }
            emit(g, Ev::StartingPieces, p);
        }
        g.setupStep = static_cast<int>(g.setupOrder.size());
        updateLongestRoad(g);
        startTurn(g, g.firstPlayer);
        g.turn = 1;
    }
    return g;
}

// ------------------------------------------------------------------ apply ---

bool apply(Game& g, const Action& a) {
    if (!legal(g, a)) return false;
    g.history.push_back(a);
    const int p = a.player;
    Player& P = g.players[p];
    const int n = nPlayers(g);

    switch (a.type) {
    case Act::PlaceSettlement:
        g.vertOwner[a.a] = p;
        g.vertLevel[a.a] = 1;
        P.settlementsLeft--;
        emit(g, Ev::Built, p, -1, 1, a.a);
        if (g.phase == Phase::SetupSettlement) {
            g.setupVertex = a.a;
            if (g.setupStep >= n) { // second settlement: starting resources
                Hand gain{};
                for (int h : g.board.verts[a.a].hexes) {
                    int r = terrainResource(g.board.hexes[h].terrain);
                    if (r >= 0 && g.bank[r] > gain[r]) gain[r]++;
                }
                add(P.res, gain);
                sub(g.bank, gain);
                if (total(gain)) emit(g, Ev::Produced, p, -1, 0, 0, gain);
            }
            g.phase = Phase::SetupRoad;
        } else {
            sub(P.res, g.rules.costSettlement);
            add(g.bank, g.rules.costSettlement);
            g.builtThisTurn = true;
        }
        updateLongestRoad(g); // a settlement can cut someone's road
        break;

    case Act::PlaceRoad:
        g.edgeOwner[a.a] = p;
        P.roadsLeft--;
        emit(g, Ev::Built, p, -1, 0, a.a);
        if (g.phase == Phase::SetupRoad) {
            g.setupStep++;
            g.setupVertex = -1;
            if (g.setupStep >= static_cast<int>(g.setupOrder.size())) {
                updateLongestRoad(g);
                startTurn(g, g.firstPlayer);
                g.turn = 1;
            } else {
                g.phase = Phase::SetupSettlement;
            }
            break;
        }
        if (g.phase == Phase::RoadBuilding) {
            g.freeRoads--;
            updateLongestRoad(g);
            if (g.freeRoads <= 0 || P.roadsLeft <= 0 || !anyLegalRoad(g, p)) g.phase = g.resumePhase;
        } else {
            sub(P.res, g.rules.costRoad);
            add(g.bank, g.rules.costRoad);
            g.builtThisTurn = true;
            updateLongestRoad(g);
        }
        break;

    case Act::BuildCity:
        g.vertLevel[a.a] = 2;
        P.citiesLeft--;
        P.settlementsLeft++;
        sub(P.res, g.rules.costCity);
        add(g.bank, g.rules.costCity);
        g.builtThisTurn = true;
        emit(g, Ev::Built, p, -1, 2, a.a);
        break;

    case Act::Roll: {
        g.die1 = g.rng.die();
        g.die2 = g.rng.die();
        int roll = g.die1 + g.die2;
        emit(g, Ev::Rolled, p, -1, g.die1, g.die2);
        if (roll == 7) {
            bool any = false;
            for (int q = 0; q < n; ++q) {
                int t = total(g.players[q].res);
                g.discardOwed[q] = t > g.rules.handLimit ? t / 2 : 0;
                any = any || g.discardOwed[q] > 0;
            }
            // For the log: everyone's hand at the moment of the 7, from the roller round.
            for (int k = 0; k < n; ++k) {
                int q = (p + k) % n;
                int devs = 0;
                for (int d = 0; d < kNumDev; ++d) devs += g.players[q].dev[d];
                emit(g, Ev::HandOnSeven, q, -1, g.discardOwed[q], devs, g.players[q].res);
            }
            g.resumePhase = Phase::Main;
            g.phase = any ? Phase::Discard : Phase::MoveRobber;
            if (!any) emit(g, Ev::NoDiscards, -1, -1, g.rules.handLimit);
        } else {
            produce(g, roll);
            g.phase = Phase::Main;
        }
        break;
    }

    case Act::Discard: {
        sub(P.res, a.h1);
        add(g.bank, a.h1);
        g.discardOwed[p] = 0;
        emit(g, Ev::Discarded, p, -1, 0, 0, a.h1, P.res);
        bool any = false;
        for (int q = 0; q < n; ++q) any = any || g.discardOwed[q] > 0;
        if (!any) g.phase = Phase::MoveRobber;
        break;
    }

    case Act::MoveRobber: {
        g.robberHex = a.a;
        emit(g, Ev::RobberMoved, p, -1, a.a);
        g.stealCandidates = robberVictims(g, p, a.a);
        if (g.stealCandidates.empty()) {
            g.phase = g.resumePhase;
        } else if (g.stealCandidates.size() == 1) {
            doSteal(g, p, g.stealCandidates[0]);
            g.stealCandidates.clear();
            g.phase = g.resumePhase;
        } else {
            g.phase = Phase::Steal;
        }
        break;
    }

    case Act::Steal:
        doSteal(g, p, a.a);
        g.stealCandidates.clear();
        g.phase = g.resumePhase;
        break;

    case Act::BuyDev: {
        Dev d = g.devDeck.back();
        g.devDeck.pop_back();
        sub(P.res, g.rules.costDev);
        add(g.bank, g.rules.costDev);
        P.dev[int(d)]++;
        P.devNew[int(d)]++;
        g.builtThisTurn = true;
        emit(g, Ev::BoughtDev, p, -1, int(d));
        break;
    }

    case Act::PlayKnight: {
        P.dev[int(Dev::Knight)]--;
        P.knights++;
        g.devPlayed = true;
        emit(g, Ev::PlayedDev, p, -1, int(Dev::Knight));
        int h = g.largestArmyOwner;
        if (h != p && P.knights >= g.rules.largestArmyMin && (h < 0 || P.knights > g.players[h].knights)) {
            g.largestArmyOwner = p;
            emit(g, Ev::LargestArmy, p, -1, P.knights);
        }
        g.resumePhase = g.phase;
        g.phase = Phase::MoveRobber;
        break;
    }

    case Act::PlayRoadBuilding:
        P.dev[int(Dev::RoadBuilding)]--;
        g.devPlayed = true;
        emit(g, Ev::PlayedDev, p, -1, int(Dev::RoadBuilding));
        g.freeRoads = 2;
        g.resumePhase = g.phase;
        g.phase = Phase::RoadBuilding;
        break;

    case Act::PlayPlenty: {
        P.dev[int(Dev::Plenty)]--;
        g.devPlayed = true;
        emit(g, Ev::PlayedDev, p, -1, int(Dev::Plenty));
        Hand h{};
        h[a.a]++;
        h[a.b]++;
        add(P.res, h);
        sub(g.bank, h);
        emit(g, Ev::PlentyTook, p, -1, 0, 0, h);
        break;
    }

    case Act::PlayMonopoly: {
        P.dev[int(Dev::Monopoly)]--;
        g.devPlayed = true;
        emit(g, Ev::PlayedDev, p, -1, int(Dev::Monopoly));
        int got = 0;
        for (int q = 0; q < n; ++q) {
            if (q == p) continue;
            got += g.players[q].res[a.a];
            g.players[q].res[a.a] = 0;
        }
        P.res[a.a] += got;
        emit(g, Ev::MonopolyTook, p, -1, a.a, got);
        break;
    }

    case Act::BankTrade: {
        Hand give{}, take{};
        give[a.a] = bankRatio(g, p, a.a);
        take[a.b] = 1;
        sub(P.res, give);
        add(g.bank, give);
        add(P.res, take);
        sub(g.bank, take);
        emit(g, Ev::BankTraded, p, -1, 0, 0, give, take);
        break;
    }

    case Act::Offer: {
        TradeOffer o;
        o.active = true;
        o.from = p;
        o.give = a.h1;
        o.want = a.h2;
        o.targets = static_cast<unsigned>(a.a) & ((1u << n) - 1) & ~(1u << p);
        g.offer = o;
        if (p == g.current) g.offersThisTurn++;
        else g.proposalsThisTurn[p]++;
        emit(g, Ev::Offered, p, p == g.current ? -1 : g.current, static_cast<int>(o.targets), 0, a.h1, a.h2);
        break;
    }

    case Act::Respond:
        if (a.a == 2) {
            g.offer.reply[p] = 2;
            g.offer.counterGive[p] = a.h1;
            g.offer.counterWant[p] = a.h2;
            emit(g, Ev::Countered, p, g.offer.from, 0, 0, a.h1, a.h2);
            break;
        }
        g.offer.reply[p] = a.a == 1 ? 1 : -1;
        emit(g, Ev::Responded, p, -1, a.a == 1);
        break;

    case Act::ConfirmTrade: {
        Player& Q = g.players[a.a];
        // The maker gives `give` and gets `want` (from a counter-offer, the other side's terms reversed).
        const Hand give = a.b == 1 ? g.offer.counterWant[a.a] : g.offer.give;
        const Hand want = a.b == 1 ? g.offer.counterGive[a.a] : g.offer.want;
        sub(P.res, give);
        add(Q.res, give);
        sub(Q.res, want);
        add(P.res, want);
        emit(g, Ev::Traded, p, a.a, 0, 0, give, want);
        g.offer = TradeOffer{};
        break;
    }

    case Act::CancelOffer:
        emit(g, Ev::OfferCancelled, p);
        g.offer = TradeOffer{};
        break;

    case Act::EndTurn:
        P.devNew.fill(0);
        startTurn(g, (g.current + 1) % n);
        break;
    }

    checkWin(g);
    return true;
}

bool anyoneCouldScore(const Game& g) { return anyoneCanScore(g); }
bool couldTakeLongestRoad(const Game& g, int p, int beat) { return canOutRoad(g, p, beat); }

} // namespace pio
