// The in-game screen: board, players, hands, dialogs, and the driver that
// lets computer players act and hands control between hot-seat humans.
#pragma once
#include "core/aisearch.hpp"
#include "core/game.hpp"
#include "ui/render.hpp"

namespace pio {

class App;

class GameScreen {
public:
    GameScreen(App& app, Game g);
    // A replay: starts from `start` and steps through `actions`.
    GameScreen(App& app, Game start, std::vector<Action> actions);
    bool isReplay() const { return replay_; }
    void frame(double dt);
    const Game& game() const { return g_; }

    // Debug/script helpers.
    void debugAuto();                       // let the AI make the waiting human's move
    void debugDiscard();                    // test only: the first human must discard 4 of 8 cards
    void debugCityTest(bool allCities);     // test only: the human on turn gets city cards (and only cities)
    void debugRoadTest();                   // test only: the human on turn, no cards, plays Road Building
    std::string debugReport() const;        // test only: phase, build mode and which build buttons are lit
    SDL_FPoint vertexPos(int v) const;
    SDL_FPoint edgePos(int e) const;
    SDL_FPoint hexPos(int h) const;
    bool debugAiTarget(SDL_FPoint& p) const; // where the AI would click for the waiting human
    // 0 nobody human to act, 1 a human starts their turn (PreRoll), 2 a human must act otherwise.
    int debugHumanState() const;

private:
    enum class Mode { None, Road, Settlement, City };
    enum class Dialog { None, Trade, Plenty, Monopoly, Menu, Help };

    // Driver.
    void runAi(double dt);
    void updateViewer();
    bool act(const Action& a);
    int humanActor() const;
    int humanCount() const;
    bool seeAll() const { return replay_ || humanCount() == 0; } // nothing to hide: show every hand

    // Replay.
    void replayTick(double dt);
    bool replayForward();
    void replayBack();
    void drawReplayControls();

    // Drawing.
    SDL_FPoint scr(float x, float y) const { return {cx_ + x * R_, cy_ + y * R_}; }
    void drawBoard();
    void computeLight(int actor); // the tiles the dice (or the bandit) point at
    bool litVertex(int v) const;
    void drawRollUnder();
    void drawRollOver();
    void drawLitOutline();
    void drawPiecesAndHighlights(int actor);
    void drawSettlement(SDL_FPoint c, Color col, float s);
    void drawCity(SDL_FPoint c, Color col, float s);
    void drawPlayers();
    void drawLog();
    int logOwner() const; // whose Mine log: a human player, or -1 (no Mine tab)
    void drawHand();
    void drawHoverInfo();
    void drawButtons(int actor);
    void drawStatus(int actor);
    void drawDice();
    void drawCost(const Hand& cost, float x, float y);

    // Dialogs (each returns after drawing; acts on clicks).
    void dialogDiscard(int p);
    void dialogSteal(int p);
    void dialogRespond(int p);
    void autoDecline();
    // Computer players' trade offers to a person on turn: gathered once a
    // turn (after the roll, or after a pause, as set), kept here unanswered
    // and shown in one window with a tab each, which doesn't block the board.
    void gatherOffers(double dt);
    void pruneOffers();
    void dialogOffers();
    // "Who goes first?" at the start of a game with people in it: the start
    // rolls (already made when the game was set up, so just as random) shown
    // one player at a time, round the table; a person clicks to roll their own.
    void dialogIntro(double dt);
    bool introHides(size_t eventIndex) const; // hidden from the log until shown
    int viewerWhoMayPropose() const; // the human who may propose a trade now, or -1
    void dialogOfferResult(int p);
    void dialogTrade(int p);
    void dialogPickResource(int p, bool monopoly);
    void dialogMenu();
    void dialogHelp();
    void dialogGameOver();
    void passScreen();
    bool resourceStepper(float x, float y, int r, int& value, int max, int held = -1); // held: cards in hand, if limited by it

    int pickVertex() const;
    int pickEdge() const;
    int pickHex() const;

    App& app_;
    Game g_;
    float cx_ = 430, cy_ = 324, R_ = 58; // the island sits evenly between the top bar and the hand

    Mode mode_ = Mode::None;
    Dialog dialog_ = Dialog::None;
    int shownViewer_ = -1;   // whose private view is on screen
    bool passing_ = false;   // "pass to the next player" screen up
    int passTo_ = -1;
    double aiTimer_ = 0;
    float helpScroll_ = 0; // how far the rules are scrolled
    AiSearch search_;      // an Expert thinking ahead (a little each frame)
    std::vector<Action> offers_; // computer players' offers to the person on turn, not answered yet
    int offersTurn_ = -1;        // the turn they were gathered on
    int offerTab_ = 0;
    bool offersHidden_ = false;
    struct IntroRoll {
        int p, total, die1, round;
        size_t event; // its place in g_.events
    };
    std::vector<IntroRoll> intro_; // the start rolls, in order
    bool introActive_ = false;
    int introShown_ = 0;           // rolls shown so far
    bool introRolling_ = false;    // the next roll's dice are tumbling
    double introTimer_ = 0;
    size_t introEnd_ = 0;          // events up to here belong to the start (and stay hidden until shown)
    double time_ = 0;
    double diceAnim_ = 0;
    size_t eventsSeen_ = 0;
    int autosavedTurn_ = -1;
    bool gameOverClosed_ = false;
    std::string toast_;
    double toastTime_ = 0;

    Hand give_{}, get_{}, discard_{};
    unsigned targets_ = 0;
    int bankGive_ = -1, bankGet_ = -1;
    int pickA_ = -1;
    bool proposing_ = false;  // the trade window is a proposal to the player on turn
    std::vector<char> lit_;     // per hex: lit by the roll / the bandit
    int litMode_ = 0;           // 0 nothing lit, 1 the rolled number, 2 the bandit
    bool countering_ = false; // the answer window is writing a counter-offer
    double proposeTimer_ = 0; // how long the human on turn has been idle (computer proposals)
    size_t actionsSeen_ = 0;
    bool lastGameSaved_ = false;

    bool replay_ = false;
    Game start_;                  // the replay's starting position (for stepping back)
    std::vector<Action> actions_; // the whole game
    size_t pos_ = 0;              // actions applied so far
    bool playing_ = true;
    int speed_ = 0;               // index into kReplaySpeeds
    double replayTimer_ = 0;

    // Map popups: shown once the mouse has been still for a second.
    float hoverX_ = -1, hoverY_ = -1;
    double hoverStill_ = 0;
    std::string panelTip_; // hover text for the player panels
    int roadShown_ = -1;   // player whose longest road is highlighted (hovering their "Road")
    // The log has two tabs, All and Mine (only lines about logOwner()); each keeps its own place.
    int logScroll_[2] = {0, 0}; // log entries hidden below the box (mouse wheel scrolls back)
    int logSeen_[2] = {0, 0};   // entries in that tab when it was last drawn
    size_t logEvents_ = 0;      // events count when the log was last drawn
    int lastViewer_ = -1;       // the human whose view was last on screen
    int logOwnerShown_ = -1;    // whose Mine tab was last drawn
    bool offersCover_ = false;  // the trade offers panel covered the log last frame
};

} // namespace pio
