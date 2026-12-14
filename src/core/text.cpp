#include "core/text.hpp"

namespace pio::text {

const char* resource(int r) {
    static const char* n[] = {"Brick", "Lumber", "Wool", "Grain", "Ore"};
    return (r >= 0 && r < kNumRes) ? n[r] : "?";
}
const char* resourceKey(int r) {
    static const char* n[] = {"brick", "lumber", "wool", "grain", "ore"};
    return (r >= 0 && r < kNumRes) ? n[r] : "any";
}
const char* terrain(Terrain t) {
    static const char* n[] = {"Hills", "Forest", "Pasture", "Fields", "Mountains", "Desert", "Sea"};
    return n[int(t)];
}
const char* terrainKey(Terrain t) {
    static const char* n[] = {"hills", "forest", "pasture", "fields", "mountains", "desert", "sea"};
    return n[int(t)];
}
const char* dev(Dev d) {
    static const char* n[] = {"Ranger", "Trailblazers", "Good Harvest", "Market Corner", "Landmark"};
    return n[int(d)];
}
const char* devKey(Dev d) {
    static const char* n[] = {"knight", "roadbuilding", "plenty", "monopoly", "vp"};
    return n[int(d)];
}
const char* devHelp(Dev d) {
    static const char* n[] = {
        "Move the bandit and rob a neighbour. Counts toward the Largest Patrol.",
        "Lay two roads for free.",
        "Take any two resources from the bank.",
        "Name a resource: every other player hands you all of theirs.",
        "Worth 1 victory point. Kept hidden; counts automatically.",
    };
    return n[int(d)];
}
const char* harbor(int kind) {
    static const char* n[] = {"2:1 Brick", "2:1 Lumber", "2:1 Wool", "2:1 Grain", "2:1 Ore", "3:1"};
    return (kind >= 0 && kind <= kHarborAny) ? n[kind] : "";
}
const char* longestRoad() { return "Longest Trail"; }
const char* largestArmy() { return "Largest Patrol"; }
const char* robber() { return "bandit"; }
const char* settlement() { return "settlement"; }
const char* city() { return "city"; }
const char* road() { return "road"; }

std::string handText(const Hand& h) {
    std::string s;
    for (int r = 0; r < kNumRes; ++r) {
        if (h[r] == 0) continue;
        if (!s.empty()) s += ", ";
        s += std::to_string(h[r]) + " " + resource(r);
    }
    return s.empty() ? "nothing" : s;
}

namespace {
std::string cards(int n) { return std::to_string(n) + (n == 1 ? " resource card" : " resource cards"); }
} // namespace

namespace {
// Names are wrapped in kMark, seat, name, kEnd, so describeRuns can find them
// without searching the text for names (which may be ordinary words).
constexpr char kMark = '\x01', kEnd = '\x02';

std::string marked(const Game& g, const Event& e, int viewer) {
    auto name = [&](int p) -> std::string {
        if (p < 0 || p >= static_cast<int>(g.players.size())) return "?";
        return std::string(1, kMark) + static_cast<char>('0' + p) + g.players[p].name + kEnd;
    };
    const std::string P = name(e.p), Q = name(e.q);
    switch (e.kind) {
    case Ev::FirstPlayerRoll: return P + " rolls " + std::to_string(e.a) + " to decide who goes first.";
    case Ev::FirstPlayerTie: return "A tie for the highest roll: " + std::to_string(e.a) + " players roll again.";
    case Ev::FirstPlayer: return P + " goes first.";
    case Ev::TurnStart: return "--- " + P + "'s turn ---";
    case Ev::Rolled: return P + " rolled " + std::to_string(e.a + e.b) + ".";
    case Ev::Produced: return P + " gets " + handText(e.h) + ".";
    case Ev::Shortage: return std::string("The bank is short of ") + resource(e.a) + ": nobody gets any.";
    case Ev::Discarded: {
        // What was given up goes back to the bank in the open; what is left is private.
        int left = total(e.h2);
        std::string s = P + " discards " + cards(total(e.h)) + " (" + handText(e.h) + "), leaving " + cards(left);
        if (left > 0 && (viewer == kSeeAll || viewer == e.p)) s += " (" + handText(e.h2) + ")";
        return s + ".";
    }
    case Ev::HandOnSeven: {
        std::string s = P + " holds " + cards(total(e.h));
        if (total(e.h) > 0 && (viewer == kSeeAll || viewer == e.p)) s += " (" + handText(e.h) + ")";
        if (e.a > 0) s += ": more than " + std::to_string(g.rules.handLimit) + ", so must discard " + std::to_string(e.a);
        else s += ": no discard";
        if (e.b > 0)
            s += ". " + std::to_string(e.b) + (e.b == 1 ? " development card is" : " development cards are") +
                 " not counted";
        return s + ".";
    }
    case Ev::RobberMoved: return P + " moves the " + robber() + ".";
    case Ev::Stole:
        if (viewer == kSeeAll || viewer == e.p || viewer == e.q) return P + " stole 1 " + resource(e.a) + " from " + Q + ".";
        return P + " stole a card from " + Q + ".";
    case Ev::StoleNothing: return P + " finds nothing to steal from " + Q + ".";
    case Ev::Built: {
        const char* what = e.a == 0 ? road() : e.a == 1 ? settlement() : city();
        return P + " builds a " + what + ".";
    }
    case Ev::BoughtDev:
        if (viewer == kSeeAll || viewer == e.p) return P + " buys a development card: " + dev(Dev(e.a)) + ".";
        return P + " buys a development card.";
    case Ev::PlayedDev: return P + " plays " + dev(Dev(e.a)) + ".";
    case Ev::MonopolyTook: return P + " takes " + std::to_string(e.b) + " " + resource(e.a) + " from the others.";
    case Ev::PlentyTook: return P + " takes " + handText(e.h) + " from the bank.";
    case Ev::BankTraded: return P + " trades " + handText(e.h) + " for " + handText(e.h2) + " with the bank.";
    case Ev::Offered:
        if (e.q >= 0) return P + " proposes a trade to " + Q + ": " + handText(e.h) + " for " + handText(e.h2) + ".";
        return P + " offers " + handText(e.h) + " for " + handText(e.h2) + ".";
    case Ev::Responded: return P + (e.a ? " accepts." : " declines.");
    case Ev::Traded: return P + " trades " + handText(e.h) + " to " + Q + " for " + handText(e.h2) + ".";
    case Ev::OfferCancelled: return P + " withdraws the offer.";
    case Ev::LongestRoad:
        if (e.p < 0) return std::string(longestRoad()) + " is set aside.";
        return P + " takes the " + longestRoad() + " (" + std::to_string(e.a) + " roads).";
    case Ev::LargestArmy: return P + " takes the " + largestArmy() + " (" + std::to_string(e.a) + " rangers).";
    case Ev::Won: return P + " wins with " + std::to_string(e.a) + " points!";
    case Ev::NoDiscards:
        return "Nobody holds more than " + std::to_string(e.a) + " resource cards, so nobody discards.";
    case Ev::Countered:
        return P + " makes a counter-offer to " + Q + ": " + handText(e.h) + " for " + handText(e.h2) + ".";
    case Ev::StartingPieces: return P + "'s starting settlements and roads are placed.";
    case Ev::Draw: return "Nobody can score any more points: the game is a draw.";
    }
    return "";
}
} // namespace

std::vector<Run> describeRuns(const Game& g, const Event& e, int viewer) {
    std::vector<Run> out;
    std::string s = marked(g, e, viewer);
    size_t i = 0;
    while (i < s.size()) {
        size_t m = s.find(kMark, i);
        if (m == std::string::npos) m = s.size();
        if (m > i) out.push_back({s.substr(i, m - i), -1});
        if (m >= s.size() || m + 1 >= s.size()) break;
        size_t end = s.find(kEnd, m + 2);
        if (end == std::string::npos) end = s.size();
        out.push_back({s.substr(m + 2, end - m - 2), s[m + 1] - '0'});
        i = end + 1;
    }
    return out;
}

std::string describe(const Game& g, const Event& e, int viewer) {
    std::string s;
    for (const Run& r : describeRuns(g, e, viewer)) s += r.s;
    return s;
}

namespace {
// The Offered event that negotiation event i belongs to, or -1.
long offerOf(const Game& g, size_t i) {
    for (size_t j = i + 1; j-- > 0;) {
        if (g.events[j].kind == Ev::Offered) return static_cast<long>(j);
        if (g.events[j].kind == Ev::TurnStart || g.events[j].kind == Ev::Traded) return -1;
    }
    return -1;
}

// Whether the offer at index o ended in a trade with `player` (their hand changed).
bool tradedWith(const Game& g, size_t o, int player) {
    for (size_t j = o + 1; j < g.events.size(); ++j) {
        const Event& e = g.events[j];
        if (e.kind == Ev::Traded) return e.p == player || e.q == player;
        if (e.kind == Ev::OfferCancelled || e.kind == Ev::Offered || e.kind == Ev::TurnStart) return false;
    }
    return false; // still open
}

// Whether event i itself names or affects `player` (turn headers aside).
bool about(const Game& g, size_t i, int player) {
    const Event& e = g.events[i];
    switch (e.kind) {
    case Ev::Offered:
    case Ev::Responded:
    case Ev::Countered:
    case Ev::OfferCancelled: {
        // Another player's offer, and every answer to it, only when it ended
        // in a trade with this player; the player's own offers always.
        long o = offerOf(g, i);
        if (o < 0) return e.p == player;
        if (g.events[o].p == player) return true;
        return tradedWith(g, static_cast<size_t>(o), player);
    }
    default: break;
    }
    if (e.p == player || e.q == player) return true;
    switch (e.kind) {
    case Ev::MonopolyTook: return true; // taken from everyone else
    case Ev::LongestRoad:
    case Ev::LargestArmy:
        // Taken from, or set aside by, the player who held it before.
        for (size_t j = i; j-- > 0;)
            if (g.events[j].kind == e.kind) return g.events[j].p == player;
        return false;
    default: return false;
    }
}
} // namespace

bool concerns(const Game& g, size_t i, int player) {
    if (player < 0 || i >= g.events.size()) return false;
    if (g.events[i].kind != Ev::TurnStart) return about(g, i, player);
    // A turn header is shown when a line about the player follows it in that turn.
    for (size_t j = i + 1; j < g.events.size() && g.events[j].kind != Ev::TurnStart; ++j)
        if (about(g, j, player)) return true;
    return false;
}

} // namespace pio::text
