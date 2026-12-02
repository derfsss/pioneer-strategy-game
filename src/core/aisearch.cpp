#include "core/aisearch.hpp"

#include <algorithm>

#include "core/ai.hpp"

namespace pio {

AiSearchSize gAiSearchSize;

namespace {

bool sameAction(const Action& a, const Action& b) {
    return a.type == b.type && a.player == b.player && a.a == b.a && a.b == b.b && a.h1 == b.h1 && a.h2 == b.h2;
}

Action make(Act t, int p, int a = -1) {
    Action x;
    x.type = t;
    x.player = p;
    x.a = a;
    return x;
}

// The moves worth comparing: the ordinary AI's choice first (it wins ties),
// then ending the turn and the best few of each thing p can build or buy now.
std::vector<Action> movesToCompare(const Game& g, int p) {
    std::vector<Action> out;
    auto add = [&](const Action& a) {
        if (!isLegal(g, a)) return;
        for (const Action& b : out)
            if (sameAction(a, b)) return;
        out.push_back(a);
    };
    add(aiChoose(g, p));
    add(make(Act::EndTurn, p));
    const Player& P = g.players[p];
    if (canAfford(g, p, g.rules.costCity) && P.citiesLeft > 0) {
        // The two cities on the most pips.
        std::vector<std::pair<int, int>> spots; // (-pips, vertex)
        for (int v = 0; v < static_cast<int>(g.board.verts.size()); ++v) {
            if (!canBuildCity(g, p, v)) continue;
            int s = 0;
            for (int h : g.board.verts[v].hexes)
                if (h != g.robberHex) s += pips(g.board.hexes[h].number);
            spots.push_back({-s, v});
        }
        std::sort(spots.begin(), spots.end());
        for (size_t i = 0; i < spots.size() && i < 2; ++i) add(make(Act::BuildCity, p, spots[i].second));
    }
    if (canAfford(g, p, g.rules.costSettlement) && P.settlementsLeft > 0) {
        // The three best places, by the AI's own valuation.
        std::vector<std::pair<float, int>> spots;
        for (int v : legalSettlementSpots(g, p)) spots.push_back({-vertexValue(g, p, v), v});
        std::sort(spots.begin(), spots.end());
        for (size_t i = 0; i < spots.size() && i < 3; ++i) add(make(Act::PlaceSettlement, p, spots[i].second));
    }
    if (canAfford(g, p, g.rules.costRoad) && P.roadsLeft > 0) {
        int e = aiRoadToward(g, p);
        if (e >= 0) add(make(Act::PlaceRoad, p, e));
    }
    if (canAfford(g, p, g.rules.costDev) && !g.devDeck.empty()) add(make(Act::BuyDev, p));
    if (canPlayDev(g, p, Dev::Knight)) add(make(Act::PlayKnight, p));
    return out;
}

std::uint64_t mix(std::uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// What p can't see, made up afresh: the other players' hands (each keeps its
// size; the cards come from all of theirs together), their unplayed
// development cards shuffled back with the deck and dealt out again, and new
// dice. Play-out k gets the same deal for every move compared.
void redeal(Game& t, int p, std::uint64_t key) {
    Rng r(key);
    const int n = static_cast<int>(t.players.size());
    std::vector<int> cards;
    std::vector<Dev> devs = t.devDeck;
    for (int q = 0; q < n; ++q) {
        if (q == p) continue;
        Player& Q = t.players[q];
        for (int res = 0; res < kNumRes; ++res)
            for (int k = 0; k < Q.res[res]; ++k) cards.push_back(res);
        for (int d = 0; d < kNumDev; ++d)
            for (int k = 0; k < Q.dev[d]; ++k) devs.push_back(static_cast<Dev>(d));
    }
    r.shuffle(cards);
    r.shuffle(devs);
    size_t ci = 0;
    for (int q = 0; q < n; ++q) {
        if (q == p) continue;
        Player& Q = t.players[q];
        const int handSize = total(Q.res);
        Q.res = Hand{};
        for (int k = 0; k < handSize; ++k) Q.res[cards[ci++]]++;
        int held = 0;
        for (int d = 0; d < kNumDev; ++d) held += Q.dev[d];
        Q.dev.fill(0);
        Q.devNew.fill(0); // (it is p's turn: nobody else bought a card this turn)
        for (int k = 0; k < held; ++k) {
            Q.dev[static_cast<int>(devs.back())]++;
            devs.pop_back();
        }
    }
    t.devDeck = devs;
    t.rng.reseed(r.next());
}

// The next action when everyone plays as the ordinary AI.
Action nextAction(const Game& g) {
    auto w = waitingOn(g);
    Action prop;
    if (g.phase == Phase::Main && !g.offer.active && w[0] == g.current && aiProposalToCurrent(g, prop)) return prop;
    return aiChoose(g, w[0]);
}

// How well p stands, in whole numbers (so every machine agrees): points
// above all, then income (weighted by p's style), cards, roads.
long long standing(const Game& g, int q, int p) {
    const Player& Q = g.players[q];
    long long v = 1000LL * totalVp(g, q);
    long long income = 0;
    for (size_t vi = 0; vi < g.board.verts.size(); ++vi) {
        if (g.vertOwner[vi] != q) continue;
        for (int h : g.board.verts[vi].hexes) {
            const int r = terrainResource(g.board.hexes[h].terrain);
            if (r < 0 || h == g.robberHex) continue;
            income += static_cast<long long>(pips(g.board.hexes[h].number)) * g.vertLevel[vi] *
                      (q == p ? aiStyleResPercent(g, p, r) : 100);
        }
    }
    v += income * 25 / 100;
    v += 10LL * std::min(total(Q.res), 7);
    int devs = 0;
    for (int d = 0; d < kNumDev; ++d) devs += Q.dev[d];
    v += 60LL * devs + 40LL * Q.knights;
    v += 20LL * std::min(Q.roadLength, 10);
    return v;
}

long long score(const Game& g, int p) {
    if (g.winner == p) return 1000000;
    if (g.winner >= 0) return -1000000;
    long long best = 0;
    for (int q = 0; q < static_cast<int>(g.players.size()); ++q)
        if (q != p) best = std::max(best, standing(g, q, p));
    return 2 * standing(g, p, p) - best;
}

} // namespace

bool aiWantsSearch(const Game& g, int p) {
    if (p < 0 || p >= static_cast<int>(g.players.size())) return false;
    const Player& P = g.players[p];
    return P.ai && P.aiLevel == kAiLevels - 1 && g.phase == Phase::Main && g.current == p && !g.offer.active &&
           gAiSearchSize.rollouts > 0;
}

void AiSearch::start(const Game& g, int p) {
    base_ = g;
    base_.events.clear();
    p_ = p;
    started_ = true;
    cands_ = movesToCompare(g, p);
    score_.assign(cands_.size(), 0);
    next_ = 0;
    total_ = cands_.size() < 2 ? 0 : static_cast<int>(cands_.size()) * gAiSearchSize.rollouts;
}

bool AiSearch::matches(const Game& g, int p) const {
    return started_ && p == p_ && g.seed == base_.seed && g.history.size() == base_.history.size() &&
           g.phase == base_.phase && g.current == base_.current;
}

bool AiSearch::step() {
    if (done()) return true;
    const int c = next_ % static_cast<int>(cands_.size());
    const int k = next_ / static_cast<int>(cands_.size());
    Game t = base_;
    if (apply(t, cands_[static_cast<size_t>(c)])) {
        redeal(t, p_, mix(base_.seed ^ (base_.history.size() * 0x9E3779B97F4A7C15ull) ^ (static_cast<std::uint64_t>(k) << 32)));
        const int until = base_.turn + gAiSearchSize.turns;
        int steps = 0;
        while (t.phase != Phase::GameOver && t.turn <= until && steps++ < 4000) {
            t.events.clear();
            Action a = nextAction(t);
            if (!apply(t, a)) {
                const int who = waitingOn(t)[0];
                if (!apply(t, make(Act::CancelOffer, who)) && !apply(t, make(Act::EndTurn, who))) break;
            }
        }
        score_[static_cast<size_t>(c)] += score(t, p_);
    } else {
        score_[static_cast<size_t>(c)] -= 10000000; // (can't happen: candidates are legal)
    }
    ++next_;
    return done();
}

Action AiSearch::result() const {
    if (cands_.empty()) return make(Act::EndTurn, p_);
    // The ordinary choice stands unless another move does clearly better.
    const long long margin = 40LL * gAiSearchSize.rollouts;
    size_t best = 0;
    for (size_t i = 1; i < cands_.size(); ++i)
        if (score_[i] > score_[best] + (best == 0 ? margin : 0)) best = i;
    return cands_[best];
}

Action aiSearchChoose(const Game& g, int p) {
    AiSearch s;
    s.start(g, p);
    while (!s.step()) {
    }
    return s.result();
}

} // namespace pio
