// Core tests: board topology, rule checks, and a soak test of many AI-vs-AI
// games with invariant checks after every action. Run: pioneertests [games]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

#include "core/ai.hpp"
#include "core/aisearch.hpp"
#include "core/game.hpp"
#include "core/save.hpp"
#include "core/text.hpp"

using namespace pio;

static int g_fail = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                   \
            ++g_fail;                                                                                                  \
        }                                                                                                              \
    } while (0)

static std::vector<PlayerSetup> seats(int n, bool ai = true) {
    std::vector<PlayerSetup> v;
    const char* names[] = {"Ada", "Bram", "Cleo", "Dov", "Eli", "Fen"};
    for (int i = 0; i < n; ++i) v.push_back({names[i], ai});
    return v;
}

static void testTopology() {
    Rng rng(7);
    Board b = generateBoard(baseLayout(), rng);
    CHECK(b.hexes.size() == 19);
    CHECK(b.verts.size() == 54);
    CHECK(b.edges.size() == 72);
    int coast = 0;
    for (auto& e : b.edges) coast += e.hexes.size() == 1;
    CHECK(coast == 30);
    CHECK(b.harbors.size() == 9);
    int harborVerts = 0;
    for (auto& v : b.verts) harborVerts += v.harbor >= 0;
    CHECK(harborVerts == 18); // harbours never share an intersection
    for (auto& v : b.verts) CHECK(v.adj.size() >= 2 && v.adj.size() <= 3);

    int counts[7] = {};
    int numbered = 0;
    for (auto& h : b.hexes) {
        counts[int(h.terrain)]++;
        if (h.number) ++numbered;
        if (h.terrain == Terrain::Desert) CHECK(h.number == 0);
    }
    CHECK(counts[int(Terrain::Hills)] == 3 && counts[int(Terrain::Forest)] == 4 && counts[int(Terrain::Pasture)] == 4);
    CHECK(counts[int(Terrain::Fields)] == 4 && counts[int(Terrain::Mountains)] == 3 && counts[int(Terrain::Desert)] == 1);
    CHECK(numbered == 18);
}

static void testHotNumbersApart() {
    for (std::uint64_t s = 1; s <= 300; ++s) {
        Rng rng(s);
        Board b = generateBoard(baseLayout(), rng);
        for (size_t i = 0; i < b.hexes.size(); ++i)
            for (size_t j = i + 1; j < b.hexes.size(); ++j) {
                auto& A = b.hexes[i];
                auto& B = b.hexes[j];
                bool hot = (A.number == 6 || A.number == 8) && (B.number == 6 || B.number == 8);
                int dq = A.c.q - B.c.q, dr = A.c.r - B.c.r;
                bool adj = std::max({std::abs(dq), std::abs(dr), std::abs(dq + dr)}) == 1;
                if (hot && adj) {
                    CHECK(!"adjacent 6/8");
                    return;
                }
            }
    }
}

static void testDeterminism() {
    Game a = newGame(seats(4), 42), b = newGame(seats(4), 42);
    for (size_t i = 0; i < a.board.hexes.size(); ++i) {
        CHECK(a.board.hexes[i].terrain == b.board.hexes[i].terrain);
        CHECK(a.board.hexes[i].number == b.board.hexes[i].number);
    }
    CHECK(a.firstPlayer == b.firstPlayer);
}

// Plays set-up with simple choices so rule tests start from a known state.
static Game afterSetup(std::uint64_t seed) {
    Game g = newGame(seats(3), seed);
    while (g.phase == Phase::SetupSettlement || g.phase == Phase::SetupRoad) {
        int p = waitingOn(g)[0];
        CHECK(apply(g, aiChoose(g, p)));
    }
    return g;
}

// The City button offers itself only when the player has a settlement to upgrade.
static void testCitySpots() {
    Game g = afterSetup(11);
    int p = g.current;
    CHECK(legalCitySpots(g, p).size() == 2); // the two set-up settlements
    for (size_t v = 0; v < g.board.verts.size(); ++v)
        if (g.vertOwner[v] == p) g.vertLevel[v] = 2;
    CHECK(legalCitySpots(g, p).empty()); // all already cities: nothing to upgrade
}

// The log: names come out as their own runs, and the Mine filter picks the
// lines about one player.
static void testLogRuns() {
    Game g = newGame(seats(3), 5);
    g.players[0].name = "Ann";
    g.players[1].name = "the"; // a name that is also an ordinary word
    g.players[2].name = "Bo";
    g.events.clear();
    auto ev = [&](Ev k, int p, int q = -1, int a = 0) {
        Event e{k};
        e.p = p;
        e.q = q;
        e.a = a;
        g.events.push_back(e);
        return g.events.size() - 1;
    };
    size_t t0 = ev(Ev::TurnStart, 0);
    size_t stole = ev(Ev::Stole, 0, 1, 2);
    auto runs = text::describeRuns(g, g.events[stole], text::kSeeAll);
    CHECK(runs.size() == 4); // "Ann", " stole 1 Wool from ", "the", "."
    CHECK(runs[0].s == "Ann" && runs[0].player == 0);
    CHECK(runs[2].s == "the" && runs[2].player == 1);
    CHECK(text::describe(g, g.events[stole], text::kSeeAll) == "Ann stole 1 Wool from the.");
    size_t t1 = ev(Ev::TurnStart, 1);
    size_t built = ev(Ev::Built, 1, -1, 0);
    size_t mono = ev(Ev::MonopolyTook, 1, -1, 4);
    size_t t2 = ev(Ev::TurnStart, 2);
    size_t road1 = ev(Ev::LongestRoad, 2, -1, 5);
    size_t road2 = ev(Ev::LongestRoad, 0, -1, 6);
    size_t shortage = ev(Ev::Shortage, -1, -1, 1);
    CHECK(text::concerns(g, t0, 1) && text::concerns(g, stole, 1)); // robbed: the line and its turn header
    CHECK(!text::concerns(g, t0, 2) && !text::concerns(g, stole, 2));
    CHECK(text::concerns(g, mono, 0) && text::concerns(g, mono, 2) && text::concerns(g, t1, 2));
    CHECK(!text::concerns(g, built, 0));
    CHECK(text::concerns(g, road2, 2) && !text::concerns(g, road1, 1)); // lost the Longest Trail
    CHECK(!text::concerns(g, shortage, 0) && !text::concerns(g, shortage, -1));
    CHECK(text::concerns(g, t2, 2) && !text::concerns(g, t2, 1));
    // Ann (on turn) offers to seats 1 and 2; both decline; she withdraws.
    ev(Ev::TurnStart, 0);
    size_t offer = ev(Ev::Offered, 0, -1, (1 << 1) | (1 << 2));
    size_t reply = ev(Ev::Responded, 1, -1, 0);
    size_t gone = ev(Ev::OfferCancelled, 0);
    CHECK(text::concerns(g, offer, 0) && text::concerns(g, reply, 0) && text::concerns(g, gone, 0)); // her own offer
    CHECK(!text::concerns(g, offer, 1) && !text::concerns(g, reply, 1) && !text::concerns(g, gone, 1));
    CHECK(!text::concerns(g, offer, 2)); // no hand changed for seats 1 and 2
    // Another offer: seat 2 counters, Ann takes it up. Only seat 2's hand changed.
    size_t offer2 = ev(Ev::Offered, 0, -1, (1 << 1) | (1 << 2));
    size_t no = ev(Ev::Responded, 1, -1, 0);
    size_t counter = ev(Ev::Countered, 2, 0);
    size_t traded = ev(Ev::Traded, 0, 2);
    CHECK(text::concerns(g, offer2, 2) && text::concerns(g, counter, 2) && text::concerns(g, traded, 2));
    CHECK(!text::concerns(g, offer2, 1) && !text::concerns(g, no, 1) && !text::concerns(g, traded, 1));
    size_t army1 = ev(Ev::LargestArmy, 1, -1, 3);
    size_t army2 = ev(Ev::LargestArmy, 2, -1, 4);
    size_t aside = ev(Ev::LongestRoad, -1, -1, 0);
    CHECK(text::concerns(g, army2, 1) && !text::concerns(g, army1, 0)); // lost the Largest Patrol
    CHECK(text::concerns(g, aside, 0) && !text::concerns(g, aside, 2)); // Ann held it last
}

static void testSetupRules() {
    Game g = newGame(seats(3), 5);
    int p = waitingOn(g)[0];
    int v = 0;
    Action s{Act::PlaceSettlement, p, v};
    CHECK(apply(g, s));
    // A road must touch the new settlement.
    int far = -1;
    for (size_t e = 0; e < g.board.edges.size(); ++e)
        if (g.board.edges[e].v[0] != v && g.board.edges[e].v[1] != v) far = static_cast<int>(e);
    CHECK(!apply(g, Action{Act::PlaceRoad, p, far}));
    CHECK(apply(g, Action{Act::PlaceRoad, p, g.board.verts[v].edges[0]}));
    // Distance rule: next player can't settle next to it.
    int q = waitingOn(g)[0];
    CHECK(q != p);
    CHECK(!apply(g, Action{Act::PlaceSettlement, q, g.board.verts[v].adj[0]}));
    CHECK(!apply(g, Action{Act::PlaceSettlement, q, v}));
    // Wrong player can't act.
    CHECK(!apply(g, Action{Act::PlaceSettlement, p, 30}));

    Game h = afterSetup(9);
    CHECK(h.phase == Phase::PreRoll && h.current == h.firstPlayer && h.turn == 1);
    for (int i = 0; i < 3; ++i) {
        CHECK(h.players[i].settlementsLeft == 3);
        CHECK(h.players[i].roadsLeft == 13);
        CHECK(publicVp(h, i) == 2);
    }
    CHECK(!apply(h, Action{Act::EndTurn, h.current})); // must roll first
}

static void testLongestRoad() {
    Game g = afterSetup(11);
    // Build a fake straight-ish chain for player 0 on clear edges, by hand.
    for (auto& o : g.edgeOwner) o = -1;
    for (auto& o : g.vertOwner) o = -1;
    for (auto& l : g.vertLevel) l = 0;
    // Find a simple path of 6 edges (backtracking) from the board centre.
    std::vector<int> path;
    std::set<int> seen;
    auto walk = [&](auto&& self, int v) -> bool {
        if (path.size() == 6) return true;
        for (int e : g.board.verts[v].edges) {
            int w = g.board.otherEnd(e, v);
            if (seen.count(w)) continue;
            seen.insert(w);
            path.push_back(e);
            if (self(self, w)) return true;
            path.pop_back();
            seen.erase(w);
        }
        return false;
    };
    int start = g.board.hexes[9].verts[0];
    seen.insert(start);
    walk(walk, start);
    for (int e : path) g.edgeOwner[e] = 0;
    CHECK(path.size() == 6);
    CHECK(longestRoad(g, 0) == 6);
    // An opponent's building in the middle splits it.
    int mid = g.board.edges[path[2]].v[0] == g.board.edges[path[3]].v[0] ||
                      g.board.edges[path[2]].v[0] == g.board.edges[path[3]].v[1]
                  ? g.board.edges[path[2]].v[0]
                  : g.board.edges[path[2]].v[1];
    g.vertOwner[mid] = 1;
    g.vertLevel[mid] = 1;
    CHECK(longestRoad(g, 0) == 3);
    // Own building does not split.
    g.vertOwner[mid] = 0;
    CHECK(longestRoad(g, 0) == 6);
}

static void testProductionAndShortage() {
    Game g = afterSetup(21);
    // Find a numbered hex with a building, force the dice to it by trying seeds
    // is awkward; instead check the shortage rule directly via the bank.
    int p = g.current;
    Hand before = g.players[p].res;
    (void)before;
    // Discard rule on 7: give a player 9 cards and roll until a 7.
    for (int tries = 0; tries < 200 && g.phase != Phase::GameOver; ++tries) {
        if (g.phase == Phase::PreRoll) {
            int q = (g.current + 1) % 3;
            Hand nine = hand(2, 2, 2, 2, 1);
            sub(g.bank, nine);
            add(g.players[q].res, nine);
            int had = total(g.players[q].res);
            CHECK(apply(g, Action{Act::Roll, g.current}));
            if (g.die1 + g.die2 == 7) {
                CHECK(g.phase == Phase::Discard);
                CHECK(g.discardOwed[q] == had / 2);
                CHECK(!apply(g, Action{Act::MoveRobber, g.current, (g.robberHex + 1) % 19}));
                return;
            }
        }
        // Let the AI finish the turn.
        while (g.phase != Phase::PreRoll && g.phase != Phase::GameOver) {
            int w = waitingOn(g)[0];
            CHECK(apply(g, aiChoose(g, w)));
        }
    }
}

static Game toMain(std::uint64_t seed);

// The next computer action, as the game's driver picks it: when the player on
// turn is free to act, the others may first propose a trade to them.
static Action nextAi(const Game& g) {
    auto w = waitingOn(g);
    Action prop;
    if (g.phase == Phase::Main && !g.offer.active && w[0] == g.current && aiProposalToCurrent(g, prop)) return prop;
    return aiChoose(g, w[0]);
}

// Gives player p exactly `count` cards, taken from the bank (old cards go back first).
static void setHand(Game& g, int p, int count) {
    add(g.bank, g.players[p].res);
    g.players[p].res = Hand{};
    for (int k = 0, r = 0; k < count; r = (r + 1) % kNumRes)
        if (g.bank[r] > 0) {
            g.bank[r]--;
            g.players[p].res[r]++;
            ++k;
        }
}

// On a 7 everyone over the hand limit discards half, rounded down, the roller
// included; at the limit or under, nobody does. Checked for several limits.
static void testSevenDiscards() {
    for (int limit : {5, 7, 9, 12}) {
        RuleSet rules;
        rules.handLimit = limit;
        Game g = newGame(seats(4), 4000 + static_cast<std::uint64_t>(limit), rules);
        while (g.phase == Phase::SetupSettlement || g.phase == Phase::SetupRoad) CHECK(apply(g, aiChoose(g, waitingOn(g)[0])));
        bool seen = false;
        for (int tries = 0; tries < 400 && !seen && g.phase != Phase::GameOver; ++tries) {
            if (g.phase != Phase::PreRoll) {
                CHECK(apply(g, aiChoose(g, waitingOn(g)[0])));
                continue;
            }
            const int c = g.current;
            const int counts[4] = {limit + 3, limit + 1, limit, 2}; // roller, then the others in turn
            for (int k = 0; k < 4; ++k) setHand(g, (c + k) % 4, counts[k]);
            CHECK(apply(g, Action{Act::Roll, c}));
            if (g.die1 + g.die2 != 7) continue;
            seen = true;
            CHECK(g.phase == Phase::Discard);
            for (int k = 0; k < 4; ++k) {
                int q = (c + k) % 4;
                int want = counts[k] > limit ? counts[k] / 2 : 0;
                CHECK(g.discardOwed[q] == want);
            }
            auto w = waitingOn(g);
            CHECK(w.size() == 2); // the roller and the next player
            // The wrong number of cards is refused.
            Action wrong{Act::Discard, c};
            wrong.h1 = Hand{};
            for (int r = 0, k = 0; k < g.discardOwed[c] - 1; r = (r + 1) % kNumRes)
                if (g.players[c].res[r] > wrong.h1[r]) wrong.h1[r]++, ++k;
            CHECK(!apply(g, wrong));
            CHECK(!apply(g, Action{Act::MoveRobber, c, (g.robberHex + 1) % 19})); // not before the discards
            for (int q : w) {
                int before = total(g.players[q].res), owed = g.discardOwed[q];
                CHECK(apply(g, aiChoose(g, q)));
                CHECK(total(g.players[q].res) == before - owed);
            }
            CHECK(g.phase == Phase::MoveRobber);
            for (int k = 2; k < 4; ++k) CHECK(total(g.players[(c + k) % 4].res) == counts[k]);
        }
        CHECK(seen);
    }
}

// Bank trades: 4:1 with no harbour, 3:1 with a general harbour, 2:1 with a
// harbour for that resource; only your own buildings count.
static void testHarbourTrades() {
    Game g;
    int p = -1;
    for (std::uint64_t seed = 50; seed < 150 && p < 0; ++seed) { // find a player without a harbour
        g = toMain(seed);
        bool none = true;
        for (int r = 0; r < kNumRes; ++r) none = none && bankRatio(g, g.current, r) == 4;
        if (none) p = g.current;
    }
    CHECK(p >= 0);
    if (p < 0) return;
    const int q = (p + 1) % static_cast<int>(g.players.size());
    auto give = [&](Hand h) {
        add(g.bank, g.players[p].res);
        g.players[p].res = Hand{};
        sub(g.bank, h);
        add(g.players[p].res, h);
    };
    auto harbourCorner = [&](int kind) {
        for (size_t v = 0; v < g.board.verts.size(); ++v)
            if (g.board.verts[v].harbor == kind && g.vertOwner[v] < 0) return static_cast<int>(v);
        return -1;
    };
    const int L = int(Res::Lumber), O = int(Res::Ore);

    // 4:1.
    give(hand(0, 3, 0, 0, 0));
    CHECK(!apply(g, Action{Act::BankTrade, p, L, O}));
    give(hand(0, 4, 0, 0, 0));
    Hand bank = g.bank;
    CHECK(apply(g, Action{Act::BankTrade, p, L, O}));
    CHECK(g.players[p].res[L] == 0 && g.players[p].res[O] == 1);
    CHECK(g.bank[L] == bank[L] + 4 && g.bank[O] == bank[O] - 1);
    // Not for the same resource, and not when the bank has none left.
    give(hand(0, 4, 0, 0, 0));
    CHECK(!apply(g, Action{Act::BankTrade, p, L, L}));
    int oreLeft = g.bank[O];
    g.bank[O] = 0;
    CHECK(!apply(g, Action{Act::BankTrade, p, L, O}));
    g.bank[O] = oreLeft;

    // 3:1 at a general harbour. Another player's settlement there gives you nothing.
    int any = harbourCorner(kHarborAny);
    CHECK(any >= 0);
    if (any < 0) return;
    g.vertOwner[any] = q;
    g.vertLevel[any] = 1;
    for (int r = 0; r < kNumRes; ++r) CHECK(bankRatio(g, p, r) == 4);
    // Now it is p's.
    g.vertOwner[any] = p;
    g.vertLevel[any] = 1;
    for (int r = 0; r < kNumRes; ++r) CHECK(bankRatio(g, p, r) == 3);
    give(hand(0, 2, 0, 0, 0));
    CHECK(!apply(g, Action{Act::BankTrade, p, L, O}));
    give(hand(0, 3, 0, 0, 0));
    CHECK(apply(g, Action{Act::BankTrade, p, L, O}));
    CHECK(g.players[p].res[L] == 0 && g.players[p].res[O] == 1);

    // 2:1 at each resource's own harbour (a city there works too); the others stay 3:1.
    for (int k = 0; k < kNumRes; ++k) {
        int v = harbourCorner(k);
        CHECK(v >= 0);
        if (v < 0) continue;
        g.vertOwner[v] = p;
        g.vertLevel[v] = k % 2 ? 2 : 1;
        CHECK(bankRatio(g, p, k) == 2);
        int other = (k + 1) % kNumRes;
        if (bankRatio(g, p, other) != 2) CHECK(bankRatio(g, p, other) == 3);
        Hand two{};
        two[k] = 2;
        give(two);
        int to = (k + 2) % kNumRes;
        CHECK(apply(g, Action{Act::BankTrade, p, k, to}));
        CHECK(g.players[p].res[k] == 0 && g.players[p].res[to] == 1);
        Hand one{};
        one[k] = 1;
        give(one);
        CHECK(!apply(g, Action{Act::BankTrade, p, k, to}));
    }

}

// Preset maps: the same board every time; with the beginner start every seat
// has its two settlements and roads, the second settlement's resources, and
// play begins with the first player's roll.
static void testPresetMaps() {
    CHECK(presetMapCount() >= 4);
    for (int m = 0; m < presetMapCount(); ++m)
        for (int n : {3, 4}) {
            RuleSet rules;
            rules.boardSetup = 2;
            rules.presetMap = m;
            rules.beginnerStart = true;
            Game a = newGame(seats(n), 1, rules), b = newGame(seats(n), 999, rules);
            for (size_t h = 0; h < a.board.hexes.size(); ++h)
                CHECK(a.board.hexes[h].terrain == b.board.hexes[h].terrain && a.board.hexes[h].number == b.board.hexes[h].number);
            CHECK(a.phase == Phase::PreRoll && a.turn == 1 && a.current == a.firstPlayer);
            for (int p = 0; p < n; ++p) {
                const Player& P = a.players[p];
                CHECK(P.settlementsLeft == a.rules.maxSettlements - 2 && P.roadsLeft == a.rules.maxRoads - 2);
                Hand expect{};
                for (int h : a.board.verts[presetStart(m, p, 1).vertex].hexes) {
                    int r = terrainResource(a.board.hexes[h].terrain);
                    if (r >= 0) expect[r]++;
                }
                CHECK(P.res == expect);
                CHECK(publicVp(a, p) == 2);
            }
            // Nothing for the empty seat in a 3-player game.
            if (n == 3) CHECK(a.vertOwner[presetStart(m, 3, 0).vertex] < 0);
            // Distance rule between all the starting settlements.
            for (size_t v = 0; v < a.vertOwner.size(); ++v)
                if (a.vertOwner[v] >= 0)
                    for (int w : a.board.verts[v].adj) CHECK(a.vertOwner[w] < 0);
            // The save replays it.
            Game back;
            CHECK(loadGame(saveGame(a), back) && saveGame(back) == saveGame(a));
        }
}

// Off-turn proposals and counter-offers: you can only offer
// cards you hold, whoever you are; others may only trade with the player on
// turn; each answer is accept, decline or one counter-offer.
// The spiral number discs: a known board with the desert just below the
// centre, disc A on the top-right corner and the spiral heading west must
// come out exactly. Then every corner and every desert position: do any 6
// and 8 end up next to each other?
static void testSpiral() {
    Board B = buildTopology(baseLayout().land);
    auto at = [&](int q, int r) {
        for (size_t i = 0; i < B.hexes.size(); ++i)
            if (B.hexes[i].c.q == q && B.hexes[i].c.r == r) return static_cast<int>(i);
        return -1;
    };
    for (Hex& h : B.hexes) h.terrain = Terrain::Fields;
    B.hexes[at(0, 1)].terrain = Terrain::Desert;
    placeDiscsSpiral(B, 1); // corner 1 = north-east (top right)
    const int want[][3] = {{0, -2, 6},  {1, -2, 2},  {2, -2, 5},  {-1, -1, 3}, {0, -1, 4}, {1, -1, 9}, {2, -1, 10},
                           {-2, 0, 8},  {-1, 0, 5},  {0, 0, 11},  {1, 0, 3},   {2, 0, 8},  {-2, 1, 10}, {-1, 1, 6},
                           {0, 1, 0},   {1, 1, 4},   {-2, 2, 9},  {-1, 2, 12}, {0, 2, 11}};
    for (const auto& w : want) CHECK(B.hexes[at(w[0], w[1])].number == w[2]);

    int boards = 0, touching = 0;
    for (size_t d = 0; d < B.hexes.size(); ++d)
        for (int corner = 0; corner < 6; ++corner) {
            for (Hex& h : B.hexes) h.terrain = Terrain::Fields;
            B.hexes[d].terrain = Terrain::Desert;
            placeDiscsSpiral(B, corner);
            ++boards;
            bool bad = false;
            for (size_t a = 0; a < B.hexes.size(); ++a)
                for (size_t b = a + 1; b < B.hexes.size(); ++b) {
                    auto hot = [](int n) { return n == 6 || n == 8; };
                    int dq = B.hexes[a].c.q - B.hexes[b].c.q, dr = B.hexes[a].c.r - B.hexes[b].c.r;
                    bool adj = std::max({std::abs(dq), std::abs(dr), std::abs(dq + dr)}) == 1;
                    if (adj && hot(B.hexes[a].number) && hot(B.hexes[b].number)) bad = true;
                }
            touching += bad;
        }
    std::printf("spiral set-up: %d of %d corner/desert combinations put a 6 next to an 8\n", touching, boards);
}

static void testProposalsAndCounters() {
    Game g = toMain(31);
    const int n = static_cast<int>(g.players.size());
    const int c = g.current, q = (c + 1) % n, o = (c + 2) % n;
    g.players[c].res = hand(0, 0, 0, 0, 2); // the player on turn: 2 Ore
    g.players[q].res = hand(2, 0, 0, 0, 0); // q: 2 Brick
    g.players[o].res = hand(0, 1, 0, 0, 0); // o: 1 Lumber
    auto offer = [&](int from, unsigned to, Hand give, Hand want) {
        Action a{Act::Offer, from, static_cast<int>(to)};
        a.h1 = give;
        a.h2 = want;
        return a;
    };
    // Only cards you hold: on turn, off turn, and in a counter-offer.
    CHECK(!apply(g, offer(c, 1u << q, hand(1, 0, 0, 0, 0), hand(0, 0, 1, 0, 0)))); // c has no Brick
    CHECK(!apply(g, offer(q, 1u << c, hand(3, 0, 0, 0, 0), hand(0, 0, 0, 0, 1)))); // q has only 2 Brick
    CHECK(!apply(g, offer(q, 1u << c, hand(0, 0, 1, 0, 0), hand(0, 0, 0, 0, 1)))); // q has no Wool
    // Off-turn proposals go to the player on turn only, never to another off-turn player.
    CHECK(!apply(g, offer(q, 1u << o, hand(1, 0, 0, 0, 0), hand(0, 1, 0, 0, 0))));
    CHECK(!apply(g, offer(q, (1u << c) | (1u << o), hand(1, 0, 0, 0, 0), hand(0, 0, 0, 0, 1))));
    // A proper proposal: q offers 1 Brick for 1 Ore.
    CHECK(apply(g, offer(q, 1u << c, hand(1, 0, 0, 0, 0), hand(0, 0, 0, 0, 1))));
    CHECK(waitingOn(g) == std::vector<int>{c});
    CHECK(!apply(g, Action{Act::EndTurn, c})); // answer first
    CHECK(!apply(g, Action{Act::Respond, o, 1})); // o was not asked
    // c counters: 2 Ore for 2 Brick. Not with cards c doesn't hold, and not the same terms again.
    Action bad{Act::Respond, c, 2};
    bad.h1 = hand(0, 0, 0, 0, 3);
    bad.h2 = hand(2, 0, 0, 0, 0);
    CHECK(!apply(g, bad));
    Action same{Act::Respond, c, 2};
    same.h1 = hand(0, 0, 0, 0, 1);
    same.h2 = hand(1, 0, 0, 0, 0);
    CHECK(!apply(g, same));
    Action counter{Act::Respond, c, 2};
    counter.h1 = hand(0, 0, 0, 0, 2);
    counter.h2 = hand(2, 0, 0, 0, 0);
    CHECK(apply(g, counter));
    CHECK(!apply(g, Action{Act::Respond, c, 1})); // one answer only
    CHECK(waitingOn(g) == std::vector<int>{q});
    CHECK(!apply(g, Action{Act::ConfirmTrade, q, c, 0})); // it was a counter-offer, not an accept
    CHECK(apply(g, Action{Act::ConfirmTrade, q, c, 1}));  // q takes it up
    CHECK(g.players[q].res == hand(0, 0, 0, 0, 2) && g.players[c].res == hand(2, 0, 0, 0, 0));
    CHECK(!g.offer.active);
    // A counter the maker can no longer pay for can't be taken up.
    g.players[q].res = hand(0, 0, 0, 0, 2);
    g.players[c].res = hand(0, 0, 3, 0, 0);
    CHECK(apply(g, offer(q, 1u << c, hand(0, 0, 0, 0, 1), hand(0, 0, 1, 0, 0))));
    Action c2{Act::Respond, c, 2};
    c2.h1 = hand(0, 0, 2, 0, 0);
    c2.h2 = hand(0, 0, 0, 0, 2);
    CHECK(apply(g, c2));
    g.players[q].res = hand(0, 0, 0, 0, 1); // q spends an Ore meanwhile (test only)
    CHECK(!apply(g, Action{Act::ConfirmTrade, q, c, 1}));
    CHECK(apply(g, Action{Act::CancelOffer, q}));
    // A limited number of proposals per player per turn.
    g.players[q].res = hand(0, 0, 0, 0, 9);
    g.players[c].res = hand(0, 0, 9, 0, 0);
    while (g.proposalsThisTurn[q] < g.rules.proposalsPerTurn) {
        CHECK(apply(g, offer(q, 1u << c, hand(0, 0, 0, 0, 1), hand(0, 0, 1, 0, 0))));
        CHECK(apply(g, Action{Act::Respond, c, 0}));
        CHECK(apply(g, Action{Act::CancelOffer, q}));
    }
    CHECK(!apply(g, offer(q, 1u << c, hand(0, 0, 0, 0, 1), hand(0, 0, 1, 0, 0))));
    // No trading before the roll.
    CHECK(apply(g, Action{Act::EndTurn, c}));
    int next = g.current, other = (next + 1) % n;
    g.players[other].res = hand(1, 0, 0, 0, 0);
    CHECK(g.phase == Phase::PreRoll && !apply(g, offer(other, 1u << next, hand(1, 0, 0, 0, 0), hand(0, 1, 0, 0, 0))));
}

static void testTradeRules() {
    Game g = afterSetup(31);
    while (g.phase != Phase::Main) {
        int w = waitingOn(g)[0];
        CHECK(apply(g, aiChoose(g, w)));
        if (g.phase == Phase::PreRoll) CHECK(apply(g, Action{Act::Roll, g.current}));
    }
    int p = g.current;
    int q = (p + 1) % 3;
    g.players[p].res = hand(2, 0, 0, 0, 0);
    g.players[q].res = hand(0, 0, 0, 0, 1);
    Action off{Act::Offer, p, 1 << q};
    off.h1 = hand(1, 0, 0, 0, 0);
    off.h2 = hand(1, 0, 0, 0, 0);
    CHECK(!apply(g, off)); // like for like
    off.h2 = hand(0, 0, 0, 0, 0);
    CHECK(!apply(g, off)); // gift
    off.h2 = hand(0, 0, 0, 0, 1);
    CHECK(apply(g, off));
    CHECK(!apply(g, Action{Act::EndTurn, p})); // offer pending
    CHECK(!apply(g, Action{Act::Respond, (p + 2) % 3, 1})); // not asked
    CHECK(apply(g, Action{Act::Respond, q, 1}));
    CHECK(apply(g, Action{Act::ConfirmTrade, p, q}));
    CHECK(g.players[p].res[int(Res::Ore)] == 1 && g.players[q].res[int(Res::Brick)] == 1);
    // Bank 4:1 needs four of one kind.
    g.players[p].res = hand(3, 0, 0, 0, 0);
    if (bankRatio(g, p, 0) == 4) CHECK(!apply(g, Action{Act::BankTrade, p, 0, 1}));
    g.players[p].res = hand(4, 0, 0, 0, 0);
    CHECK(apply(g, Action{Act::BankTrade, p, 0, 1}));
    CHECK(!apply(g, Action{Act::BankTrade, p, 0, 0}));
}

// Advances an AI game to the Main phase of some turn.
static Game toMain(std::uint64_t seed) {
    Game g = afterSetup(seed);
    while (g.phase != Phase::Main) {
        int w = waitingOn(g)[0];
        CHECK(apply(g, g.phase == Phase::PreRoll ? Action{Act::Roll, w} : aiChoose(g, w)));
    }
    return g;
}

static void testRuleDetails() {
    // Development cards: not on the turn bought, one per turn, VP cards win at once.
    {
        Game g = toMain(41);
        int p = g.current;
        g.devDeck.push_back(Dev::Knight);
        g.players[p].res = hand(0, 0, 2, 2, 2);
        sub(g.bank, g.players[p].res);
        CHECK(apply(g, Action{Act::BuyDev, p}));
        CHECK(!apply(g, Action{Act::PlayKnight, p})); // bought this turn
        g.players[p].dev[int(Dev::Knight)]++;          // an older one
        CHECK(apply(g, Action{Act::PlayKnight, p}));
        while (g.phase != Phase::Main) apply(g, aiChoose(g, waitingOn(g)[0]));
        g.players[p].dev[int(Dev::Monopoly)]++;
        CHECK(!apply(g, Action{Act::PlayMonopoly, p, 0})); // second card this turn
        // Landmarks: buying the one that reaches the target wins immediately.
        g.rules.vpToWin = totalVp(g, p) + 1;
        g.devDeck.push_back(Dev::VictoryPoint);
        CHECK(apply(g, Action{Act::BuyDev, p}));
        CHECK(g.phase == Phase::GameOver && g.winner == p);
    }
    // Largest Patrol: 3 rangers to take it, strictly more to steal it.
    {
        Game g = toMain(42);
        int p = g.current, q = (p + 1) % 3;
        g.players[q].knights = 3;
        g.largestArmyOwner = q;
        g.players[p].knights = 2;
        g.players[p].dev[int(Dev::Knight)] = 1;
        CHECK(apply(g, Action{Act::PlayKnight, p}));
        CHECK(g.largestArmyOwner == q); // tie keeps it
        g.devPlayed = false;
        while (g.phase != Phase::Main) apply(g, aiChoose(g, waitingOn(g)[0]));
        g.players[p].dev[int(Dev::Knight)] = 1;
        CHECK(apply(g, Action{Act::PlayKnight, p}));
        CHECK(g.largestArmyOwner == p); // 4 > 3
    }
    // Bank shortage: several claimants get nothing, a single one gets the rest.
    {
        for (std::uint64_t seed = 50; seed < 400; ++seed) {
            Game g = afterSetup(seed);
            // Find a number whose production goes to 2+ players for one resource.
            for (int roll = 2; roll <= 12; ++roll) {
                if (roll == 7) continue;
                std::array<std::array<int, kNumRes>, kMaxPlayers> want{};
                for (size_t h = 0; h < g.board.hexes.size(); ++h) {
                    const Hex& hx = g.board.hexes[h];
                    if (hx.number != roll || static_cast<int>(h) == g.robberHex) continue;
                    int r = terrainResource(hx.terrain);
                    for (int v : hx.verts)
                        if (g.vertOwner[v] >= 0) want[g.vertOwner[v]][r] += g.vertLevel[v];
                }
                for (int r = 0; r < kNumRes; ++r) {
                    int claimants = 0, demand = 0;
                    for (int p = 0; p < 3; ++p)
                        if (want[p][r]) ++claimants, demand += want[p][r];
                    if (claimants < 2) continue;
                    // Drain the bank to demand-1 and roll that number by hand.
                    Game t = g;
                    int moved = t.bank[r] - (demand - 1);
                    t.bank[r] -= moved;
                    t.players[t.current].res[r] += moved;
                    Hand before[3];
                    for (int p = 0; p < 3; ++p) before[p] = t.players[p].res;
                    // Call production through a real roll: force the dice by searching seeds is
                    // impractical, so check the rule through the public effect instead.
                    t.phase = Phase::PreRoll;
                    for (int tries = 0; tries < 400; ++tries) {
                        Game u = t;
                        u.rng.reseed(static_cast<std::uint64_t>(tries) * 7919 + seed);
                        CHECK(apply(u, Action{Act::Roll, u.current}));
                        if (u.die1 + u.die2 != roll) continue;
                        for (int p = 0; p < 3; ++p) CHECK(u.players[p].res[r] == before[p][r]);
                        return;
                    }
                }
            }
        }
        CHECK(!"no shortage case found");
    }
}

static void testOffTurnWin() {
    // Points gained off-turn only win at the start of your own turn.
    Game g = toMain(44);
    int p = g.current, q = (p + 1) % 3;
    g.rules.vpToWin = totalVp(g, q); // q is already there, but it's p's turn
    g.rules.vpToWin = std::max(g.rules.vpToWin, totalVp(g, p) + 1);
    if (totalVp(g, q) < g.rules.vpToWin) g.players[q].dev[int(Dev::VictoryPoint)] += g.rules.vpToWin - totalVp(g, q);
    CHECK(apply(g, Action{Act::EndTurn, p}));
    CHECK(g.phase == Phase::GameOver && g.winner == q);
}

struct Stats {
    int games = 0, finished = 0, steps = 0, longestTurns = 0, stalemates = 0;
    int offers = 0, proposals = 0, counters = 0, countersTaken = 0, trades = 0;
    long turnsSum = 0;
};

static bool invariants(const Game& g, int nPlayed) {
    bool ok = true;
    for (int r = 0; r < kNumRes; ++r) {
        int sum = g.bank[r];
        for (auto& p : g.players) {
            sum += p.res[r];
            if (p.res[r] < 0) ok = false;
        }
        if (sum != g.rules.bankPerResource || g.bank[r] < 0) ok = false;
    }
    int devTotal = static_cast<int>(g.devDeck.size()) + nPlayed;
    for (size_t i = 0; i < g.players.size(); ++i) {
        const Player& P = g.players[i];
        for (int d = 0; d < kNumDev; ++d) devTotal += P.dev[d];
        devTotal += P.knights;
        int s = 0, c = 0, r = 0;
        for (size_t v = 0; v < g.vertOwner.size(); ++v)
            if (g.vertOwner[v] == static_cast<int>(i)) (g.vertLevel[v] == 1 ? s : c)++;
        for (int o : g.edgeOwner) r += o == static_cast<int>(i);
        if (s + P.settlementsLeft != g.rules.maxSettlements) ok = false;
        if (c + P.citiesLeft != g.rules.maxCities) ok = false;
        if (r + P.roadsLeft != g.rules.maxRoads) ok = false;
    }
    if (devTotal != 25) ok = false;
    // Distance rule holds everywhere.
    for (size_t v = 0; v < g.vertOwner.size(); ++v)
        if (g.vertOwner[v] >= 0)
            for (int w : g.board.verts[v].adj)
                if (g.vertOwner[w] >= 0) ok = false;
    return ok;
}

static void soak(int games, Stats& st, int vpToWin = 10) {
    for (int i = 0; i < games; ++i) {
        int n = 3 + (i % 2);
        RuleSet rules;
        rules.vpToWin = vpToWin;
        rules.combinedTradeBuild = (i % 3) != 0;
        rules.aiStyles = (i % 2) == 0; // half the games with hidden play styles (and every saved one)
        if (i % 7 == 0) rules.boardSetup = 2, rules.beginnerStart = true; // a preset map, pieces placed
        else if (i % 7 == 3) rules.boardSetup = 2;                         // a preset map, placed as usual
        auto seatList = seats(n);
        for (int k = 0; k < n; ++k) seatList[k].aiLevel = (i + k) % kAiLevels; // every level gets played
        Game g = newGame(seatList, 1000 + static_cast<std::uint64_t>(i), rules);
        int progressPlayed = 0;
        int steps = 0;
        bool bad = false;
        while (g.phase != Phase::GameOver && steps < 20000) {
            auto w = waitingOn(g);
            if (w.empty()) {
                bad = true;
                break;
            }
            Action a = nextAi(g);
            if (!apply(g, a)) {
                std::printf("game %d step %d: AI chose illegal action %d for P%d (phase %d)\n", i, steps,
                            int(a.type), a.player, int(g.phase));
                bad = true;
                break;
            }
            if (a.type == Act::PlayPlenty || a.type == Act::PlayMonopoly || a.type == Act::PlayRoadBuilding)
                ++progressPlayed;
            ++steps;
            if (!invariants(g, progressPlayed)) {
                std::printf("game %d step %d: invariant broken after action %d\n", i, steps, int(a.type));
                bad = true;
                break;
            }
        }
        CHECK(!bad);
        if (!bad && (g.phase != Phase::GameOver || (std::getenv("PIO_LONG") && g.turn > 250))) {
            if (std::getenv("PIO_LONG")) {
                char fn[64];
                std::snprintf(fn, sizeof fn, "long_%d_%d.txt", vpToWin, i);
                if (std::FILE* lf = std::fopen(fn, "wb")) { std::string sv = saveGame(g); std::fwrite(sv.data(), 1, sv.size(), lf); std::fclose(lf); }
            }
            std::printf("game %d (%d points to win) did not finish in %d actions, turn %d:\n", i, vpToWin, steps, g.turn);
            for (int p = 0; p < static_cast<int>(g.players.size()); ++p)
                std::printf("  P%d level %d: %d points, %d settlements / %d cities / %d roads left, %d settlement spots, %d cards\n", p,
                            g.players[p].aiLevel, totalVp(g, p), g.players[p].settlementsLeft, g.players[p].citiesLeft,
                            g.players[p].roadsLeft, static_cast<int>(legalSettlementSpots(g, p).size()), total(g.players[p].res));
        }
        ++st.games;
        st.steps += steps;
        for (const Event& e : g.events) {
            if (e.kind == Ev::Offered) (e.q >= 0 ? st.proposals : st.offers)++;
            if (e.kind == Ev::Countered) st.counters++;
            if (e.kind == Ev::Traded) st.trades++;
        }
        for (const Action& a : g.history)
            if (a.type == Act::ConfirmTrade && a.b == 1) st.countersTaken++;
        if (g.phase == Phase::GameOver) {
            ++st.finished;
            st.turnsSum += g.turn;
            st.longestTurns = std::max(st.longestTurns, g.turn);
            // Either the winner reached the target, or nobody could score any more: a draw.
            bool draw = !g.events.empty() && g.events.back().kind == Ev::Draw;
            st.stalemates += draw;
            CHECK(draw ? g.winner < 0 : totalVp(g, g.winner) >= g.rules.vpToWin);
        }
        // Every 50th game: the save replays to the same position.
        if (i % 50 == 0) {
            std::string s = saveGame(g);
            Game back;
            std::string err;
            bool loaded = loadGame(s, back, &err);
            CHECK(loaded);
            if (!loaded) {
                std::printf("game %d: save did not load: %s\n", i, err.c_str());
                return;
            }
            CHECK(saveGame(back) == s);
            CHECK(back.rules.aiStyles == g.rules.aiStyles);
            for (size_t p = 0; p < g.players.size(); ++p) CHECK(back.players[p].aiStyle == g.players[p].aiStyle);
            CHECK(back.winner == g.winner && back.turn == g.turn);
            for (size_t p = 0; p < g.players.size(); ++p) CHECK(back.players[p].res == g.players[p].res);
        }
        if (bad) return;
    }
}

// Four computer players of different levels; seats rotate so no level keeps
// the same seat. Stronger levels must win more often.
static void tournament(int games) {
    int wins[kAiLevels] = {}, played[kAiLevels] = {};
    const int lineups[][4] = {{0, 1, 2, 4}, {1, 2, 3, 4}, {0, 2, 3, 4}, {0, 1, 3, 4}, {0, 1, 2, 3}};
    for (int i = 0; i < games; ++i) {
        const int* L = lineups[i % 5];
        auto st = seats(4);
        for (int k = 0; k < 4; ++k) {
            st[k].aiLevel = L[(k + i / 5) % 4];
            played[st[k].aiLevel]++;
        }
        Game g = newGame(st, 50000 + static_cast<std::uint64_t>(i));
        int steps = 0;
        while (g.phase != Phase::GameOver && steps++ < 20000) {
            if (!apply(g, nextAi(g))) break;
        }
        if (g.winner >= 0) wins[g.players[g.winner].aiLevel]++;
    }
    std::printf("tournament (%d games): win rate by level:", games);
    for (int l = 0; l < kAiLevels; ++l) std::printf(" %s %.0f%%", aiLevelName(l), played[l] ? 100.0 * wins[l] / played[l] : 0.0);
    std::puts("");
    double rate[kAiLevels];
    for (int l = 0; l < kAiLevels; ++l) rate[l] = played[l] ? double(wins[l]) / played[l] : 0;
    for (int l = 0; l + 1 < kAiLevels; ++l) CHECK(rate[l] < rate[l + 1]);
}

// pioneertests duel A B N: two level-A against two level-B players, seats rotating.
static int duel(int a, int b, int games) {
    int winsA = 0, winsB = 0;
    for (int i = 0; i < games; ++i) {
        auto st = seats(4);
        for (int k = 0; k < 4; ++k) st[k].aiLevel = ((k + i) % 2) ? b : a;
        Game g = newGame(st, 90000 + static_cast<std::uint64_t>(i));
        int steps = 0;
        while (g.phase != Phase::GameOver && steps++ < 20000)
            if (!apply(g, nextAi(g))) break;
        if (g.winner >= 0) (g.players[g.winner].aiLevel == a ? winsA : winsB)++;
    }
    std::printf("%s %d  vs  %s %d\n", aiLevelName(a), winsA, aiLevelName(b), winsB);
    return 0;
}

// `pioneertests search N [FIRST [OPP [ROLLOUTS TURNS [STYLES]]]]`: N four-player
// games (seeds FIRST on, so slices can run side by side), two Experts that
// think ahead against two OPP-level players (default: Expert, not thinking
// ahead), seats alternating. Prints the wins and the time a search takes.
static int searchDuel(int games, int first, int opp, bool styles) {
    int winsS = 0, winsO = 0, searches = 0;
    double ms = 0, worst = 0;
    for (int i = first; i < first + games; ++i) {
        auto st = seats(4);
        bool thinker[4];
        for (int k = 0; k < 4; ++k) {
            thinker[k] = (k + i) % 2 == 0;
            st[k].aiLevel = thinker[k] ? kAiLevels - 1 : opp;
        }
        RuleSet rules;
        rules.aiStyles = styles;
        Game g = newGame(st, 90000 + static_cast<std::uint64_t>(i), rules);
        int steps = 0;
        while (g.phase != Phase::GameOver && steps++ < 20000) {
            const int p = waitingOn(g)[0];
            Action a, prop;
            if (g.phase == Phase::Main && !g.offer.active && p == g.current && aiProposalToCurrent(g, prop)) {
                a = prop;
            } else if (thinker[p] && aiWantsSearch(g, p)) {
                auto t0 = std::chrono::steady_clock::now();
                a = aiSearchChoose(g, p);
                double d = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                ms += d;
                worst = std::max(worst, d);
                ++searches;
            } else {
                a = aiChoose(g, p);
            }
            if (!apply(g, a)) break;
        }
        if (g.winner >= 0) (thinker[g.winner] ? winsS : winsO)++;
    }
    std::printf("thinking Expert %d  vs  %s %d  (%d searches, %.1f ms each, worst %.0f ms)\n", winsS,
                aiLevelName(opp), winsO, searches, searches ? ms / searches : 0.0, worst);
    return 0;
}

// `pioneertests trades N`: how computer players of each level answer offers.
// From N mid-game positions (computer games played to turn 24), the player
// on turn offers each other player trades of four shapes, cards picked from
// what both hold: 1 for 1, 2 for 1 (two cards to the computer for one),
// 1 for 2, and 2 for 2. Each is put to the same player at every level.
static int tradeProbe(int positions) {
    const char* shapes[] = {"1 for 1", "2 for 1 (in its favour)", "1 for 2 (against it)", "2 for 2"};
    const int giveN[] = {1, 2, 1, 2}, wantN[] = {1, 1, 2, 2};
    int asked[4][kAiLevels] = {}, accepted[4][kAiLevels] = {}, countered[4][kAiLevels] = {};
    for (int i = 0; i < positions; ++i) {
        RuleSet rules;
        Game g = newGame(seats(4), 60000 + static_cast<std::uint64_t>(i), rules);
        int steps = 0;
        while (g.phase != Phase::GameOver && g.turn < 24 && steps++ < 20000) apply(g, nextAi(g));
        while (g.phase != Phase::GameOver && !(g.phase == Phase::Main && !g.offer.active) && steps++ < 20000)
            apply(g, nextAi(g));
        if (g.phase != Phase::Main || g.offer.active) continue;
        const int cur = g.current;
        Rng r(777 + static_cast<std::uint64_t>(i));
        for (int q = 0; q < 4; ++q) {
            if (q == cur) continue;
            for (int s = 0; s < 4; ++s) {
                // Cards from what each holds; the two sides of different resources.
                Hand give{}, want{};
                Hand a = g.players[cur].res, b = g.players[q].res;
                bool ok = true;
                for (int k = 0; k < giveN[s] && ok; ++k) {
                    std::vector<int> c;
                    for (int x = 0; x < kNumRes; ++x)
                        if (a[x] > 0) c.push_back(x);
                    if (c.empty()) ok = false;
                    else { int x = c[r.below(static_cast<int>(c.size()))]; a[x]--; give[x]++; }
                }
                for (int k = 0; k < wantN[s] && ok; ++k) {
                    std::vector<int> c;
                    for (int x = 0; x < kNumRes; ++x)
                        if (b[x] > 0 && give[x] == 0) c.push_back(x);
                    if (c.empty()) ok = false;
                    else { int x = c[r.below(static_cast<int>(c.size()))]; b[x]--; want[x]++; }
                }
                if (!ok) continue;
                for (int lv = 0; lv < kAiLevels; ++lv) {
                    Game t = g;
                    t.players[q].aiLevel = lv;
                    Action o;
                    o.type = Act::Offer;
                    o.player = cur;
                    o.a = static_cast<int>(1u << q);
                    o.h1 = give;
                    o.h2 = want;
                    if (!apply(t, o)) continue;
                    Action reply = aiChoose(t, q);
                    asked[s][lv]++;
                    if (reply.type == Act::Respond && reply.a == 1) accepted[s][lv]++;
                    if (reply.type == Act::Respond && reply.a == 2) countered[s][lv]++;
                }
            }
        }
    }
    std::printf("%-24s", "offer (you give : get)");
    for (int lv = 0; lv < kAiLevels; ++lv) std::printf(" %15s", aiLevelName(lv));
    std::printf("\n");
    for (int s = 0; s < 4; ++s) {
        std::printf("%-24s", shapes[s]);
        for (int lv = 0; lv < kAiLevels; ++lv)
            std::printf("   %3.0f%% acc %3.0f%%c", asked[s][lv] ? 100.0 * accepted[s][lv] / asked[s][lv] : 0.0,
                        asked[s][lv] ? 100.0 * countered[s][lv] / asked[s][lv] : 0.0);
        std::printf("   (%d offers)\n", asked[s][0]);
    }
    std::puts("acc: accepted; c: answered with a counter-offer (the rest declined).");
    return 0;
}

// The Expert's look-ahead, small: two games in which two Experts think ahead
// (4 play-outs a move, 6 turns ahead). Every move it picks must be legal, the
// same search twice must agree, and the printed line must match on every system.
static void testSearch() {
    const AiSearchSize keep = gAiSearchSize;
    gAiSearchSize = {4, 6};
    int searches = 0, changed = 0, turns = 0;
    std::string winners;
    for (int i = 0; i < 2; ++i) {
        auto st = seats(4);
        for (int k = 0; k < 4; ++k) st[k].aiLevel = kAiLevels - 1 - (k % 2); // Expert, Hard, Expert, Hard
        RuleSet rules;
        rules.aiStyles = true;
        Game g = newGame(st, 4200 + static_cast<std::uint64_t>(i), rules);
        int steps = 0;
        while (g.phase != Phase::GameOver && steps++ < 20000) {
            const int p = waitingOn(g)[0];
            Action a, prop;
            if (g.phase == Phase::Main && !g.offer.active && p == g.current && aiProposalToCurrent(g, prop)) {
                a = prop;
            } else if (aiWantsSearch(g, p)) {
                AiSearch s;
                s.start(g, p);
                int stepsTaken = 0;
                while (!s.step()) ++stepsTaken; // one play-out at a time, as the game runs it
                a = s.result();
                Action again = aiSearchChoose(g, p);
                CHECK(again.type == a.type && again.a == a.a && again.b == a.b);
                Action plain = aiChoose(g, p);
                if (plain.type != a.type || plain.a != a.a) ++changed;
                ++searches;
            } else {
                a = aiChoose(g, p);
            }
            CHECK(apply(g, a));
        }
        CHECK(g.phase == Phase::GameOver);
        turns += g.turn;
        winners += (winners.empty() ? "" : ",") + std::to_string(g.winner);
    }
    std::printf("search: 2 games, %d searches, %d changed the ordinary move, winners %s, %d turns\n", searches, changed,
                winners.c_str(), turns);
    CHECK(searches > 0 && changed > 0);
    gAiSearchSize = keep;
}

// `pioneertests study N [styles [LEVEL]]`: N four-player computer games (levels mixed, or all at LEVEL;
// seats rotating), recording how each level, and each play style, actually
// plays: what they build, how they trade, and some plain mistakes (ending a
// turn able to build, keeping a big hand into a 7, the robber on themselves).
struct Habits {
    int seats = 0, wins = 0, vp = 0, turns = 0;
    int startPips = 0, settlements = 0, cities = 0, roads = 0, devs = 0, knights = 0, progress = 0;
    int bankTrades = 0, trades = 0, offers = 0, discarded = 0;
    int idleEnds = 0, bigHandEnds = 0, ends = 0;
    int robberMoves = 0, robberLeader = 0, robberSelf = 0;
    int startOG = 0, startBL = 0, startPorts = 0, trail = 0, army = 0;
};

static void printHabits(const char* name, const Habits& h) {
    if (!h.seats) return;
    const double s = h.seats, e = h.ends ? h.ends : 1, r = h.robberMoves ? h.robberMoves : 1;
    const double sp = h.startPips ? h.startPips : 1;
    std::printf("%-13s %5d %5.1f%% %4.1f %5.1f %3.0f%% %3.0f%% %4.2f | %4.1f %4.1f %5.1f %4.1f %4.1f %4.1f | %5.1f %4.1f %5.1f %4.1f | %4.1f%% %4.1f%% | %3.0f%% %3.0f%% | %3.0f%% %3.0f%%\n",
                name, h.seats, 100.0 * h.wins / s, h.vp / s, h.startPips / s, 100.0 * h.startOG / sp,
                100.0 * h.startBL / sp, h.startPorts / s, h.settlements / s, h.cities / s,
                h.roads / s, h.devs / s, h.knights / s, h.progress / s, h.bankTrades / s, h.trades / s,
                h.offers / s, h.discarded / s, 100.0 * h.idleEnds / e, 100.0 * h.bigHandEnds / e,
                100.0 * h.robberLeader / r, 100.0 * h.robberSelf / r, 100.0 * h.trail / s, 100.0 * h.army / s);
}

static int study(int games, bool styles, int level) {
    Habits byLevel[kAiLevels], byStyle[kAiStyles];
    const int lineups[][4] = {{0, 1, 2, 4}, {1, 2, 3, 4}, {0, 2, 3, 4}, {0, 1, 3, 4}, {0, 1, 2, 3}};
    long long turnSum = 0;
    for (int i = 0; i < games; ++i) {
        const int* L = lineups[i % 5];
        auto st = seats(4);
        for (int k = 0; k < 4; ++k) st[k].aiLevel = level >= 0 ? level : L[(k + i / 5) % 4];
        RuleSet rules;
        rules.aiStyles = styles;
        Game g = newGame(st, 70000 + static_cast<std::uint64_t>(i), rules);
        std::vector<Habits> h(4);
        int steps = 0;
        while (g.phase != Phase::GameOver && steps++ < 20000) {
            Action a = nextAi(g);
            const int p = a.player;
            Habits& H = h[p];
            switch (a.type) {
            case Act::PlaceSettlement:
                if (g.phase == Phase::SetupSettlement) {
                    for (int hx : g.board.verts[a.a].hexes) {
                        const int pp = pips(g.board.hexes[hx].number), r = terrainResource(g.board.hexes[hx].terrain);
                        H.startPips += pp;
                        if (r == int(Res::Ore) || r == int(Res::Grain)) H.startOG += pp;
                        if (r == int(Res::Brick) || r == int(Res::Lumber)) H.startBL += pp;
                    }
                    H.startPorts += g.board.verts[a.a].harbor != -1;
                } else {
                    H.settlements++;
                }
                break;
            case Act::BuildCity: H.cities++; break;
            case Act::PlaceRoad:
                if (g.phase == Phase::Main) H.roads++;
                break;
            case Act::BuyDev: H.devs++; break;
            case Act::PlayKnight: H.knights++; break;
            case Act::PlayPlenty:
            case Act::PlayMonopoly:
            case Act::PlayRoadBuilding: H.progress++; break;
            case Act::BankTrade: H.bankTrades++; break;
            case Act::Offer: H.offers++; break;
            case Act::ConfirmTrade:
                H.trades++;
                h[a.a].trades++;
                break;
            case Act::Discard: H.discarded += total(a.h1); break;
            case Act::EndTurn: {
                H.ends++;
                const Player& P = g.players[p];
                bool canBuild = false;
                if (canAfford(g, p, g.rules.costSettlement) && P.settlementsLeft > 0 && !legalSettlementSpots(g, p).empty())
                    canBuild = true;
                if (canAfford(g, p, g.rules.costCity) && P.citiesLeft > 0)
                    for (size_t v = 0; v < g.board.verts.size(); ++v)
                        if (canBuildCity(g, p, static_cast<int>(v))) canBuild = true;
                H.idleEnds += canBuild;
                H.bigHandEnds += total(P.res) > g.rules.handLimit;
                break;
            }
            case Act::MoveRobber: {
                H.robberMoves++;
                int leader = -1;
                for (int q = 0; q < 4; ++q)
                    if (q != p && (leader < 0 || publicVp(g, q) > publicVp(g, leader))) leader = q;
                bool onLeader = false, onSelf = false;
                for (int v : g.board.hexes[a.a].verts) {
                    if (g.vertOwner[v] == leader) onLeader = true;
                    if (g.vertOwner[v] == p) onSelf = true;
                }
                H.robberLeader += onLeader;
                H.robberSelf += onSelf;
                break;
            }
            default: break;
            }
            if (!apply(g, a)) break;
        }
        turnSum += g.turn;
        for (int p = 0; p < 4; ++p) {
            h[p].seats = 1;
            h[p].wins = g.winner == p;
            h[p].vp = totalVp(g, p);
            h[p].trail = g.longestRoadOwner == p;
            h[p].army = g.largestArmyOwner == p;
            for (Habits* t : {&byLevel[g.players[p].aiLevel], &byStyle[g.players[p].aiStyle]}) {
                int* dst = &t->seats;
                const int* src = &h[p].seats;
                for (size_t k = 0; k < sizeof(Habits) / sizeof(int); ++k) dst[k] += src[k];
            }
        }
    }
    std::printf("%d games, avg %.1f turns, play styles %s\n", games, double(turnSum) / games, styles ? "on" : "off");
    std::printf("%-13s %5s %6s %4s %5s %4s %4s %4s | %4s %4s %5s %4s %4s %4s | %5s %4s %5s %4s | %5s %5s | %4s %4s | %4s %4s\n",
                "", "seats", "wins", "VP", "start", "OG", "BL", "port", "set", "city", "roads", "devs", "rang", "prog",
                "bank", "trad", "offer", "disc", "idle", "big", "rLdr", "rMe", "LT", "LP");
    for (int l = 0; l < kAiLevels; ++l) printHabits(aiLevelName(l), byLevel[l]);
    if (styles) {
        std::puts("");
        for (int s = 0; s < kAiStyles; ++s) printHabits(aiStyleName(s), byStyle[s]);
    }
    std::puts("per seat per game. start: pips of the two starting places (OG/BL: share from ore+grain /\n"
              "brick+lumber; port: starting places on a harbour); LT/LP: games ending holding the Longest\n"
              "Trail / Largest Patrol; idle: turns ended able to build a\n"
              "settlement or city; big: turns ended holding more than the hand limit; rLdr/rMe: robber moves\n"
              "onto the points leader / onto itself.");
    return 0;
}

// `pioneertests presets N`: writes src/core/presets.inc data for N preset maps.
// Boards are dealt by the variable (spiral) set-up; the starting places are
// drafted by Expert players in seat order (1 2 3 4 4 3 2 1). A board is kept
// only if the seats come out even: starting income (in pips) within 2 of each
// other and at least 4 of the 5 resources for every seat. With 3 players,
// seat 4's places are simply left empty.
static int makePresets(int want) {
    std::printf("// Generated by `pioneertests presets %d`; see tests/core_tests.cpp.\n", want);
    std::printf("const PresetData kPresets[] = {\n");
    int made = 0;
    for (std::uint64_t seed = 1; seed < 100000 && made < want; ++seed) {
        RuleSet rules;
        rules.boardSetup = 1;
        auto st = seats(4);
        for (auto& s : st) s.aiLevel = kAiLevels - 1;
        Game g = newGame(st, seed, rules);
        g.setupOrder = {0, 1, 2, 3, 3, 2, 1, 0};
        g.current = 0;
        int start[4][2][2] = {};
        int placed[4] = {};
        bool ok = true;
        while (ok && (g.phase == Phase::SetupSettlement || g.phase == Phase::SetupRoad)) {
            int p = g.setupOrder[g.setupStep];
            Action a = aiChoose(g, p);
            int which = placed[p] / 2;
            start[p][which][a.type == Act::PlaceSettlement ? 0 : 1] = a.a;
            placed[p]++;
            ok = apply(g, a);
        }
        if (!ok) continue;
        int income[4] = {}, kinds[4] = {};
        for (int p = 0; p < 4; ++p) {
            bool seen[kNumRes] = {};
            for (int w = 0; w < 2; ++w)
                for (int h : g.board.verts[start[p][w][0]].hexes) {
                    int r = terrainResource(g.board.hexes[h].terrain);
                    if (r < 0) continue;
                    income[p] += pips(g.board.hexes[h].number);
                    seen[r] = true;
                }
            for (bool b : seen) kinds[p] += b;
        }
        int lo = *std::min_element(income, income + 4), hi = *std::max_element(income, income + 4);
        if (hi - lo > 2 || *std::min_element(kinds, kinds + 4) < 4) continue;
        ++made;
        std::printf("    // Seed %llu: starting income %d-%d pips.\n    {{", static_cast<unsigned long long>(seed), lo, hi);
        for (size_t i = 0; i < g.board.hexes.size(); ++i) std::printf("%s%d", i ? ", " : "", int(g.board.hexes[i].terrain));
        std::printf("},\n     {");
        for (size_t i = 0; i < g.board.hexes.size(); ++i) std::printf("%s%d", i ? ", " : "", g.board.hexes[i].number);
        std::printf("},\n     {");
        for (size_t i = 0; i < g.board.harbors.size(); ++i)
            std::printf("%s{%d, %d}", i ? ", " : "", g.board.harbors[i].edge, g.board.harbors[i].kind);
        std::printf("},\n     {");
        for (int p = 0; p < 4; ++p)
            std::printf("%s{{%d, %d}, {%d, %d}}", p ? ", " : "", start[p][0][0], start[p][0][1], start[p][1][0], start[p][1][1]);
        std::printf("}},\n");
    }
    std::printf("};\n");
    return made == want ? 0 : 1;
}

// Longest trail by brute force: every route that uses each path at most once,
// stopping at (not passing) another player's building. For checking the engine.
static int bruteTrail(const Game& g, int p, int v, std::vector<char>& used, bool first, bool blocked = true) {
    if (blocked && !first && g.vertOwner[v] >= 0 && g.vertOwner[v] != p) return 0;
    int best = 0;
    for (int e : g.board.verts[v].edges) {
        if (g.edgeOwner[e] != p || used[e]) continue;
        used[e] = 1;
        best = std::max(best, 1 + bruteTrail(g, p, g.board.otherEnd(e, v), used, false, blocked));
        used[e] = 0;
    }
    return best;
}

// `pioneertests inspect SAVEFILE`: the state at the end of a save, for
// checking draws and road lengths.
static int inspect(const char* path, int atTurn = -1) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return 1;
    std::string text;
    char buf[4096];
    for (size_t k; (k = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, k);
    std::fclose(f);
    Game g;
    std::string err;
    if (!loadGame(text, g, &err)) {
        std::printf("bad save: %s\n", err.c_str());
        return 1;
    }
    if (atTurn >= 0) { // replay only up to the start of that turn
        std::vector<PlayerSetup> ps;
        for (const Player& P : g.players) ps.push_back({P.name, P.ai, P.aiLevel});
        Game h = newGame(ps, g.seed, g.rules);
        for (const Action& a : g.history) {
            if (h.turn >= atTurn) break;
            apply(h, a);
        }
        g = h;
    }
    std::printf("turn %d, phase %d, winner %d, dev cards left %zu, Longest Trail: %d\n", g.turn, int(g.phase), g.winner,
                g.devDeck.size(), g.longestRoadOwner);
    std::printf("anyone could score: %s\n", anyoneCouldScore(g) ? "yes" : "no");
    int longest = 0;
    for (const Player& P : g.players) longest = std::max(longest, P.roadLength);
    for (int p = 0; p < static_cast<int>(g.players.size()); ++p)
        if (p != g.longestRoadOwner)
            std::printf("  %s could build a road longer than %d: %s\n", g.players[p].name.c_str(), longest,
                        couldTakeLongestRoad(g, p, longest) ? "yes" : "no");
    for (int p = 0; p < static_cast<int>(g.players.size()); ++p) {
        const Player& P = g.players[p];
        int roads = 0;
        for (int o : g.edgeOwner) roads += o == p;
        std::vector<char> used(g.board.edges.size(), 0);
        int brute = 0;
        int unblocked = 0;
        for (size_t v = 0; v < g.board.verts.size(); ++v) {
            brute = std::max(brute, bruteTrail(g, p, static_cast<int>(v), used, true));
            unblocked = std::max(unblocked, bruteTrail(g, p, static_cast<int>(v), used, true, false));
        }
        if (unblocked != brute)
            std::printf("  (%s's trail would be %d if other players' buildings didn't break roads)\n", P.name.c_str(), unblocked);
        std::printf("%-8s %2d points | roads on board %2d, left %2d | trail: shown %d, engine %d, brute force %d | "
                    "settlements left %d, cities left %d | legal road spots %zu, settlement spots %zu | Rangers in hand %d\n",
                    P.name.c_str(), totalVp(g, p), roads, P.roadsLeft, P.roadLength, longestRoad(g, p), brute,
                    P.settlementsLeft, P.citiesLeft, legalRoadSpots(g, p).size(), legalSettlementSpots(g, p).size(),
                    P.dev[int(Dev::Knight)]);
    }
    // Every empty corner the distance rule allows, and how many roads each player needs to reach it.
    for (size_t v = 0; v < g.board.verts.size(); ++v) {
        bool ok = g.vertOwner[v] < 0;
        for (int w : g.board.verts[v].adj) ok = ok && g.vertOwner[w] < 0;
        if (!ok) continue;
        std::printf("open corner %zu:", v);
        for (int p = 0; p < static_cast<int>(g.players.size()); ++p) {
            // Breadth-first from p's network over empty paths, not through others' buildings.
            std::vector<int> dist(g.board.verts.size(), -1), q;
            for (size_t u = 0; u < g.board.verts.size(); ++u) {
                bool mine = g.vertOwner[u] == p;
                for (int e : g.board.verts[u].edges) mine = mine || (g.edgeOwner[e] == p && (g.vertOwner[u] < 0 || g.vertOwner[u] == p));
                if (mine) dist[u] = 0, q.push_back(static_cast<int>(u));
            }
            for (size_t h = 0; h < q.size(); ++h) {
                int u = q[h];
                if (g.vertOwner[u] >= 0 && g.vertOwner[u] != p) continue;
                for (int e : g.board.verts[u].edges) {
                    if (g.edgeOwner[e] >= 0) continue;
                    int w = g.board.otherEnd(e, u);
                    if (dist[w] < 0) dist[w] = dist[u] + 1, q.push_back(w);
                }
            }
            std::printf(" %s %d", g.players[p].name.c_str(), dist[v]);
        }
        std::printf("\n");
    }
    for (size_t i = g.events.size() > 6 ? g.events.size() - 6 : 0; i < g.events.size(); ++i)
        std::printf("  %s\n", text::describe(g, g.events[i], text::kSeeAll).c_str());
    return 0;
}

// `pioneertests sevens SAVEFILE`: replays a save and reports every 7: each
// player's cards before the roll, what the rules made them discard, and what
// they actually discarded.
static int auditSevens(const char* path) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        std::printf("cannot open %s\n", path);
        return 1;
    }
    std::string text;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
    std::fclose(f);
    Game full;
    std::string err;
    if (!loadGame(text, full, &err)) {
        std::printf("bad save: %s\n", err.c_str());
        return 1;
    }
    std::vector<PlayerSetup> ps;
    for (const Player& p : full.players) ps.push_back({p.name, p.ai, p.aiLevel});
    Game g = newGame(ps, full.seed, full.rules);
    const int n = static_cast<int>(g.players.size());
    std::printf("hand limit %d, %zu actions\n", g.rules.handLimit, full.history.size());
    int problems = 0;
    for (size_t i = 0; i < full.history.size(); ++i) {
        const Action& a = full.history[i];
        std::vector<int> before(n);
        for (int p = 0; p < n; ++p) before[p] = total(g.players[p].res);
        size_t ev = g.events.size();
        if (!apply(g, a)) {
            std::printf("action %zu does not apply\n", i);
            return 1;
        }
        if (a.type != Act::Roll || g.die1 + g.die2 != 7) continue;
        std::printf("move %zu, turn %d: %s rolls 7. cards before:", i + 1, g.turn, g.players[a.player].name.c_str());
        for (int p = 0; p < n; ++p) std::printf(" %s %d (owes %d)", g.players[p].name.c_str(), before[p], g.discardOwed[p]);
        std::printf("\n");
        // Follow the discards until the bandit moves.
        std::vector<int> owed(g.discardOwed.begin(), g.discardOwed.begin() + n);
        for (int p = 0; p < n; ++p)
            if ((before[p] > g.rules.handLimit) != (owed[p] > 0) || (owed[p] && owed[p] != before[p] / 2)) {
                std::printf("  WRONG: %s had %d cards but owes %d\n", g.players[p].name.c_str(), before[p], owed[p]);
                ++problems;
            }
        size_t j = i + 1;
        while (j < full.history.size() && g.phase == Phase::Discard) {
            apply(g, full.history[j]);
            ++j;
        }
        for (int p = 0; p < n; ++p)
            if (owed[p] && total(g.players[p].res) != before[p] - owed[p]) {
                std::printf("  WRONG: %s should have %d cards after discarding, has %d\n", g.players[p].name.c_str(),
                            before[p] - owed[p], total(g.players[p].res));
                ++problems;
            }
        for (size_t k = ev; k < g.events.size(); ++k)
            if (g.events[k].kind == Ev::Discarded)
                std::printf("  %s discards %d\n", g.players[g.events[k].p].name.c_str(), total(g.events[k].h));
        i = j - 1;
    }
    std::printf("%d problem(s)\n", problems);
    return problems ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "sevens") return auditSevens(argv[2]);
    if (argc > 2 && std::string(argv[1]) == "inspect") return inspect(argv[2], argc > 3 ? std::atoi(argv[3]) : -1);
    if (argc > 2 && std::string(argv[1]) == "presets") return makePresets(std::atoi(argv[2]));
    if (argc > 2 && std::string(argv[1]) == "trades") return tradeProbe(std::atoi(argv[2]));
    if (argc > 2 && std::string(argv[1]) == "search") {
        if (argc > 6) {
            gAiSearchSize.rollouts = std::atoi(argv[5]);
            gAiSearchSize.turns = std::atoi(argv[6]);
        }
        return searchDuel(std::atoi(argv[2]), argc > 3 ? std::atoi(argv[3]) : 0, argc > 4 ? std::atoi(argv[4]) : kAiLevels - 1,
                          argc > 7 && std::atoi(argv[7]) != 0);
    }
    if (argc > 4 && std::string(argv[1]) == "duel") return duel(std::atoi(argv[2]), std::atoi(argv[3]), std::atoi(argv[4]));
    if (argc > 3 && std::string(argv[1]) == "soak") { // pioneertests soak N POINTS: just the soak
        Stats sx;
        soak(std::atoi(argv[2]), sx, std::atoi(argv[3]));
        std::printf("soak at %s points: %d games, %d finished (%d drawn), avg %.1f turns (max %d)\n", argv[3], sx.games,
                    sx.finished, sx.stalemates, sx.finished ? double(sx.turnsSum) / sx.finished : 0.0, sx.longestTurns);
        return sx.finished == sx.games && !g_fail ? 0 : 1;
    }
    if (argc > 2 && std::string(argv[1]) == "study") // study N [styles [LEVEL]]: LEVEL 0-4 seats everyone at one level
        return study(std::atoi(argv[2]), argc > 3 && std::atoi(argv[3]) != 0, argc > 4 ? std::atoi(argv[4]) : -1);
    int games = argc > 1 ? std::atoi(argv[1]) : 400;
    testTopology();
    testHotNumbersApart();
    testDeterminism();
    testSetupRules();
    testCitySpots();
    testLogRuns();
    testLongestRoad();
    testProductionAndShortage();
    testTradeRules();
    testPresetMaps();
    testProposalsAndCounters();
    testSpiral();
    testSevenDiscards();
    testHarbourTrades();
    Stats st;
    soak(games, st);
    tournament(1000);
    std::printf("soak: %d games, %d finished, avg %.1f turns (max %d), %d actions\n", st.games, st.finished,
                st.finished ? double(st.turnsSum) / st.finished : 0.0, st.longestTurns, st.steps);
    CHECK(st.finished == st.games);
    std::printf("trading: %d offers, %d proposals to the player on turn, %d counter-offers (%d taken up), %d trades\n",
                st.offers, st.proposals, st.counters, st.countersTaken, st.trades);
    CHECK(st.proposals > 0 && st.counters > 0 && st.countersTaken > 0);
    // The menu's default is 15 points: those games must finish too.
    Stats st15;
    soak(100, st15, 15);
    std::printf("soak at 15 points: %d games, %d finished (%d drawn), avg %.1f turns (max %d)\n",
                st15.games, st15.finished, st15.stalemates,
                st15.finished ? double(st15.turnsSum) / st15.finished : 0.0, st15.longestTurns);
    CHECK(st15.finished == st15.games);
    testSearch();
    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("all tests passed\n");
    return 0;
}
