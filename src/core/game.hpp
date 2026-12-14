// Game state and the action API. Everything that changes the game goes
// through apply(): the UI (for humans), the AI and save-file replay all use
// the same validated actions, so no caller can break a rule.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/board.hpp"
#include "core/rng.hpp"
#include "core/rules.hpp"
#include "core/types.hpp"

namespace pio {

constexpr int kMaxPlayers = 6;

enum class Phase : std::uint8_t {
    SetupSettlement, // set-up: place a free settlement
    SetupRoad,       // set-up: place a free road next to it
    PreRoll,         // turn start: roll (or play a development card first)
    Discard,         // a 7: players over the hand limit discard
    MoveRobber,      // move the robber (after a 7 or a knight)
    Steal,           // choose whom to rob
    Main,            // trade and build
    RoadBuilding,    // placing free roads from a development card
    GameOver,
};

enum class Act : std::uint8_t {
    PlaceSettlement, // a = vertex
    PlaceRoad,       // a = edge
    BuildCity,       // a = vertex
    Roll,
    Discard,         // h1 = cards
    MoveRobber,      // a = hex
    Steal,           // a = victim
    BuyDev,
    PlayKnight,
    PlayRoadBuilding,
    PlayPlenty,      // a, b = resources
    PlayMonopoly,    // a = resource
    BankTrade,       // a = resource given, b = resource taken (one card)
    Offer,           // h1 = offered, h2 = wanted, a = bitmask of players asked
    Respond,         // a = 1 accept, 0 decline
    ConfirmTrade,    // a = the accepting player to trade with
    CancelOffer,
    EndTurn,
};

struct Action {
    Act type = Act::EndTurn;
    int player = 0;
    int a = -1, b = -1;
    Hand h1{}, h2{};
};

// Things that happened, for the log and animations. Structured, so the UI can
// word them itself and hide private details (what was stolen) from others.
enum class Ev : std::uint8_t {
    FirstPlayerRoll, // p, a = roll, b = the first die
    FirstPlayer,     // p
    TurnStart,       // p
    Rolled,          // p, a, b = dice
    Produced,        // p, h = cards
    Shortage,        // a = resource nobody got
    Discarded,       // p, h = cards given up (public), h2 = resource cards left (private to p)
    HandOnSeven,     // p, a = cards owed, b = development cards held, h = resource cards (private to p)
    RobberMoved,     // p, a = hex
    Stole,           // p, q = victim, a = resource (private to p and q)
    StoleNothing,    // p, q
    Built,           // p, a = what (0 road, 1 settlement, 2 city), b = where
    BoughtDev,       // p, a = card (private to p)
    PlayedDev,       // p, a = card
    MonopolyTook,    // p, a = resource, b = count
    PlentyTook,      // p, h
    BankTraded,      // p, h = given, h2 = taken
    Offered,         // p, q = the player on turn (a proposal to them) or -1, a = seats asked (bits; 0 in older saves), h = give, h2 = want
    Responded,       // p, a = accepted?
    Traded,          // p, q, h = p gave, h2 = p got
    OfferCancelled,  // p
    LongestRoad,     // p (-1 = set aside), a = length
    LargestArmy,     // p, a = knights
    Won,             // p, a = points
    Draw,            // nobody can score any more points: the game is drawn
    NoDiscards,      // a 7, but nobody holds more than the limit (a = limit)
    FirstPlayerTie,  // a = how many tied for the highest start roll
    Countered,       // p, h = would give, h2 = would want (to the offer's maker)
    StartingPieces,  // p: a preset start placed this player's settlements and roads
};

struct Event {
    Ev kind;
    int p = -1, q = -1;
    int a = 0, b = 0;
    Hand h{}, h2{};
};

// Computer skill, from Beginner (0) to Expert (4).
constexpr int kAiLevels = 5;
constexpr int kAiStyles = 8; // balanced, expander, city builder, aggressive, cautious, trader, spoiler, road builder

struct PlayerSetup {
    std::string name;
    bool ai = false;
    int aiLevel = 2;
};

struct Player {
    std::string name;
    bool ai = false;
    int aiLevel = 2;
    int aiStyle = 0;                   // hidden play style (see ai.hpp); 0 = balanced
    Hand res{};
    std::array<int, kNumDev> dev{};    // held (not yet played), incl. new ones
    std::array<int, kNumDev> devNew{}; // bought this turn
    int knights = 0;                   // knight cards played
    int settlementsLeft = 0, citiesLeft = 0, roadsLeft = 0;
    int roadLength = 0;                // longest continuous road
};

// An open trade offer. It is made either by the player whose turn it is (to
// any of the others) or, as a proposal, by another player to the player on
// turn. Each player asked may accept, decline or make one counter-offer;
// the offer's maker then trades with one of them or withdraws.
struct TradeOffer {
    bool active = false;
    int from = -1;
    Hand give{}, want{};
    unsigned targets = 0;
    std::array<int, kMaxPlayers> reply{}; // 0 waiting, 1 accept, -1 decline, 2 counter-offer
    // A counter-offer, from the answering player's side: what they would give and want instead.
    std::array<Hand, kMaxPlayers> counterGive{}, counterWant{};
};

struct Game {
    RuleSet rules;
    Board board;
    std::vector<Player> players;
    Rng rng;
    std::uint64_t seed = 0;

    std::vector<int> vertOwner;      // -1 none
    std::vector<int> vertLevel;      // 0 none, 1 settlement, 2 city
    std::vector<int> edgeOwner;      // -1 none
    Hand bank{};
    std::vector<Dev> devDeck;        // draw from the back
    int robberHex = -1;

    Phase phase = Phase::SetupSettlement;
    Phase resumePhase = Phase::Main; // where to go after robber / road building
    int current = 0;
    int firstPlayer = 0;
    int turn = 0;                    // 0 during set-up
    int setupStep = 0;
    std::vector<int> setupOrder;
    int setupVertex = -1;            // settlement just placed in set-up
    std::array<int, kMaxPlayers> discardOwed{};
    std::vector<int> stealCandidates;
    bool devPlayed = false;
    bool builtThisTurn = false;
    int freeRoads = 0;
    int offersThisTurn = 0;
    std::array<int, kMaxPlayers> proposalsThisTurn{}; // proposals made to the player on turn
    int longestRoadOwner = -1;
    int largestArmyOwner = -1;
    int winner = -1;
    int die1 = 0, die2 = 0;
    TradeOffer offer;

    std::vector<Event> events;       // appended by apply(); the UI drains it
    std::vector<Action> history;     // every accepted action (for saves)
};

// Starts a game: board, decks, first player. Deterministic for a seed.
Game newGame(const std::vector<PlayerSetup>& players, std::uint64_t seed, const RuleSet& rules = RuleSet{},
             const BoardLayout& layout = baseLayout());

// Applies an action if it is legal. Returns false (and changes nothing) if not.
bool apply(Game& g, const Action& a);
bool isLegal(const Game& g, const Action& a);

// The draw check: could anyone still gain a point? (Used at the start of each
// turn; when not, the game is drawn.) And its road part: could p, with the
// roads left, build a continuous road longer than `beat`?
bool anyoneCouldScore(const Game& g);
bool couldTakeLongestRoad(const Game& g, int p, int beat);

// The players who must act now. During a trade offer this is the players
// asked who have not answered (then the offerer). During discards it is
// everyone who still owes cards.
std::vector<int> waitingOn(const Game& g);

// Queries used by the UI and the AI.
bool canPlaceSettlement(const Game& g, int p, int v);
bool canPlaceRoad(const Game& g, int p, int e);
bool canBuildCity(const Game& g, int p, int v);
bool canAfford(const Game& g, int p, const Hand& cost);
bool canTrade(const Game& g, int p);
bool canPlayDev(const Game& g, int p, Dev d);
int bankRatio(const Game& g, int p, int res);
int publicVp(const Game& g, int p);
int totalVp(const Game& g, int p);
// Longest continuous road; extraEdge (if >= 0) counts as p's, to try a road first.
int longestRoad(const Game& g, int p, int extraEdge = -1);
// The paths of one longest continuous road of p (for showing it on the board).
std::vector<int> longestRoadEdges(const Game& g, int p);
std::vector<int> robberVictims(const Game& g, int p, int hex);
std::vector<int> legalSettlementSpots(const Game& g, int p);
std::vector<int> legalCitySpots(const Game& g, int p);
std::vector<int> legalRoadSpots(const Game& g, int p);

} // namespace pio
