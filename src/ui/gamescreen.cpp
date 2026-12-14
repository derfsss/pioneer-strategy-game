#include "ui/gamescreen.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/ai.hpp"
#include "core/text.hpp"
#include "ui/app.hpp"

namespace pio {

namespace {
constexpr float kSqrt3 = 1.7320508f;
const Color kInk{40, 30, 20};
const Color kPaper{248, 238, 214};
const Color kGold{240, 200, 110};
const Color kWhite{255, 250, 240};
const Color kPanel{34, 30, 40, 225};
const Color kPanelEdge{200, 170, 110};

// Panel layout (right column and bottom strip).
constexpr float kRightX = 868, kRightW = 404;
constexpr float kHandY = 616;

Color dim(Color c, float f) {
    return Color{static_cast<Uint8>(c.r * f), static_cast<Uint8>(c.g * f), static_cast<Uint8>(c.b * f), c.a};
}
Color alpha(Color c, Uint8 a) { return Color{c.r, c.g, c.b, a}; }

Action mk(Act t, int p, int a = -1, int b = -1) {
    Action x;
    x.type = t;
    x.player = p;
    x.a = a;
    x.b = b;
    return x;
}

constexpr int kReplaySpeeds[] = {1, 2, 4, 8, 16};
constexpr int kNumReplaySpeeds = 5;

double aiDelay(int speed, bool quick) {
    static const double main[] = {1.1, 0.55, 0.18, 0.0};
    static const double fast[] = {0.5, 0.25, 0.08, 0.0};
    speed = std::clamp(speed, 0, 3);
    return quick ? fast[speed] : main[speed];
}
// Whether p can pay for and place one more road, settlement or city now.
bool canBuild(const Game& g, int p, const Hand& cost, const std::vector<int>& spots) {
    return canAfford(g, p, cost) && !spots.empty();
}
bool roadOk(const Game& g, int p) { return canBuild(g, p, g.rules.costRoad, legalRoadSpots(g, p)); }
bool settlementOk(const Game& g, int p) {
    return canBuild(g, p, g.rules.costSettlement, legalSettlementSpots(g, p));
}
bool cityOk(const Game& g, int p) { return canBuild(g, p, g.rules.costCity, legalCitySpots(g, p)); }

} // namespace

GameScreen::GameScreen(App& app, Game g) : app_(app), g_(std::move(g)) {
    // A loaded game arrives with its history; its sounds have already been heard.
    eventsSeen_ = g_.turn > 0 ? g_.events.size() : 0;
    autosavedTurn_ = g_.turn;
    // A new game with people in it starts with "Who goes first?".
    bool people = false;
    for (const Player& P : g_.players) people = people || !P.ai;
    if (people && g_.history.empty()) {
        int round = 0;
        for (size_t i = 0; i < g_.events.size(); ++i) {
            const Event& e = g_.events[i];
            if (e.kind == Ev::FirstPlayerTie) ++round;
            if (e.kind == Ev::FirstPlayerRoll) intro_.push_back({e.p, e.a, e.b, round, i});
        }
        introActive_ = !intro_.empty();
        introEnd_ = g_.events.size();
    }
}

bool GameScreen::introHides(size_t i) const {
    if (!introActive_ || i >= introEnd_) return false;
    // Shown: everything up to the last roll revealed, and a tie that followed it
    // (when the next roll belongs to a new round).
    if (introShown_ == 0) return true;
    const size_t upTo = static_cast<size_t>(introShown_) < intro_.size() ? intro_[static_cast<size_t>(introShown_)].event
                                                                          : intro_.back().event + 1;
    return i >= upTo;
}

GameScreen::GameScreen(App& app, Game start, std::vector<Action> actions)
    : app_(app), g_(start), replay_(true), start_(std::move(start)), actions_(std::move(actions)) {}

// ------------------------------------------------------------------ replay --

bool GameScreen::replayForward() {
    if (pos_ >= actions_.size()) return false;
    if (!apply(g_, actions_[pos_])) {
        SDL_Log("Replay: action %u does not apply; stopping", static_cast<unsigned>(pos_));
        actions_.resize(pos_);
        return false;
    }
    ++pos_;
    return true;
}

void GameScreen::replayBack() {
    if (pos_ == 0) return;
    // Rebuild from the start: the engine has no undo, and replaying is fast.
    size_t target = pos_ - 1;
    g_ = start_;
    pos_ = 0;
    while (pos_ < target && replayForward()) {}
    eventsSeen_ = g_.events.size(); // no sounds for what was skipped over
    diceAnim_ = 0;
    gameOverClosed_ = false;
}

void GameScreen::replayTick(double dt) {
    const Input& in = app_.in;
    if (in.key == SDLK_SPACE) {
        if (!playing_ && pos_ >= actions_.size()) { // at the end: play again from the start
            g_ = start_;
            pos_ = 0;
            eventsSeen_ = 0;
            gameOverClosed_ = false;
        }
        playing_ = !playing_;
        replayTimer_ = 0;
    } else if (in.key == SDLK_RIGHT) {
        playing_ = false;
        replayForward();
    } else if (in.key == SDLK_LEFT) {
        playing_ = false;
        replayBack();
    }
    if (!playing_) return;
    if (pos_ >= actions_.size()) {
        playing_ = false;
        return;
    }
    // Same pacing as computer players at normal speed, divided by the replay speed.
    replayTimer_ += dt;
    for (;;) {
        bool quick = g_.offer.active || g_.phase == Phase::Discard;
        double delay = (quick ? 0.25 : 0.7) / kReplaySpeeds[speed_];
        if (replayTimer_ < delay) break;
        replayTimer_ -= delay;
        if (!replayForward()) {
            playing_ = false;
            break;
        }
    }
}

void GameScreen::drawReplayControls() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const bool atEnd = pos_ >= actions_.size();
    float x0 = kRightX, y0 = 570;
    if (gfx.button(in, x0, y0, 130, 44, "< Step", pos_ > 0)) {
        playing_ = false;
        replayBack();
    }
    if (gfx.button(in, x0 + 137, y0, 130, 44, playing_ ? "Pause" : atEnd ? "Play again" : "Play")) {
        app_.in.key = 0;
        if (!playing_ && atEnd) {
            g_ = start_;
            pos_ = 0;
            eventsSeen_ = 0;
            gameOverClosed_ = false;
        }
        playing_ = !playing_;
        replayTimer_ = 0;
    }
    if (gfx.button(in, x0 + 274, y0, 130, 44, "Step >", !atEnd)) {
        playing_ = false;
        replayForward();
    }
    float sy = y0 + 51;
    for (int i = 0; i < kNumReplaySpeeds; ++i) {
        std::string s = "x" + std::to_string(kReplaySpeeds[i]);
        if (gfx.button(in, x0 + i * 82, sy, 76, 40, s, true, speed_ == i, Font::Small)) speed_ = i;
    }
    float py = sy + 47;
    gfx.text("Replay: move " + std::to_string(pos_) + " of " + std::to_string(actions_.size()), x0 + 4, py + 2,
             kGold, Font::Small);
    gfx.text("Space: play/pause   Left/Right: step", x0 + 4, py + 20, Color{200, 190, 170}, Font::Small);
    if (gfx.button(in, x0 + 274, py, 130, 44, "Exit replay") || in.escape) app_.toMenu();
}

// ------------------------------------------------------------------ driver --

void GameScreen::debugAuto() {
    if (introActive_) {
        introActive_ = false;
        return;
    }
    auto w = waitingOn(g_);
    for (int p : w)
        if (!g_.players[p].ai) {
            apply(g_, aiChoose(g_, p));
            return;
        }
}

void GameScreen::debugDiscard() {
    for (size_t p = 0; p < g_.players.size(); ++p) {
        if (g_.players[p].ai) continue;
        Player& P = g_.players[p];
        add(g_.bank, P.res);
        P.res = hand(3, 3, 2, 0, 0); // 8 cards, none of Grain or Ore
        sub(g_.bank, P.res);
        g_.discardOwed.fill(0);
        g_.discardOwed[p] = 4;
        g_.resumePhase = Phase::Main;
        g_.phase = Phase::Discard;
        return;
    }
}

// The human on turn, or -1.
static int humanOnTurn(const Game& g) {
    return g.current >= 0 && !g.players[g.current].ai ? g.current : -1;
}

void GameScreen::debugCityTest(bool allCities) {
    int h = humanOnTurn(g_);
    if (h < 0) return;
    Player& P = g_.players[h];
    add(g_.bank, P.res);
    P.res = g_.rules.costCity;
    sub(g_.bank, P.res);
    if (allCities)
        for (size_t v = 0; v < g_.vertOwner.size(); ++v)
            if (g_.vertOwner[v] == h && g_.vertLevel[v] == 1 && P.citiesLeft > 0) {
                g_.vertLevel[v] = 2;
                P.citiesLeft--;
                P.settlementsLeft++;
            }
    g_.phase = Phase::Main;
}

void GameScreen::debugRoadTest() {
    int h = humanOnTurn(g_);
    if (h < 0) return;
    Player& P = g_.players[h];
    add(g_.bank, P.res);
    P.res = Hand{};
    P.dev[int(Dev::RoadBuilding)]++;
    g_.devPlayed = false;
    g_.phase = Phase::Main;
    apply(g_, mk(Act::PlayRoadBuilding, h));
}

std::string GameScreen::debugReport() const {
    static const char* modes[] = {"none", "road", "settlement", "city"};
    int h = humanOnTurn(g_);
    bool main = h >= 0 && dialog_ == Dialog::None && !passing_ && !g_.offer.active && g_.phase == Phase::Main;
    std::string r = "phase=" + std::to_string(int(g_.phase)) + " mode=" + modes[int(mode_)];
    const int tab = logOwner() >= 0 && app_.settings.logMine ? 1 : 0;
    r += std::string(" log=") + (tab ? "mine" : "all") + " logOwner=" + std::to_string(logOwner()) +
         " logLines=" + std::to_string(logSeen_[tab]) + " logScroll=" + std::to_string(logScroll_[tab]);
    if (h < 0) return r + " (no human on turn)";
    const Player& P = g_.players[h];
    r += std::string(" road=") + (main && roadOk(g_, h) ? "lit" : "dim");
    r += std::string(" settlement=") + (main && settlementOk(g_, h) ? "lit" : "dim");
    r += std::string(" city=") + (main && cityOk(g_, h) ? "lit" : "dim");
    r += " cards=" + std::to_string(total(P.res)) + " roadsLeft=" + std::to_string(P.roadsLeft) +
         " freeRoads=" + std::to_string(g_.freeRoads) + " citySpots=" + std::to_string(legalCitySpots(g_, h).size());
    return r;
}

int GameScreen::debugHumanState() const {
    if (introActive_) return 2;
    if (g_.phase == Phase::GameOver) return 3;
    if (passing_) return 4;
    int h = humanActor();
    if (h < 0) return 0;
    return (h == g_.current && g_.phase == Phase::PreRoll) ? 1 : 2;
}

bool GameScreen::debugAiTarget(SDL_FPoint& p) const {
    int h = humanActor();
    if (h < 0) return false;
    Action a = aiChoose(g_, h);
    if (a.type == Act::PlaceSettlement || a.type == Act::BuildCity) p = vertexPos(a.a);
    else if (a.type == Act::PlaceRoad) p = edgePos(a.a);
    else if (a.type == Act::MoveRobber) p = hexPos(a.a);
    else return false;
    return true;
}

SDL_FPoint GameScreen::vertexPos(int v) const { return scr(g_.board.verts[v].x, g_.board.verts[v].y); }
SDL_FPoint GameScreen::hexPos(int h) const { return scr(g_.board.hexes[h].x, g_.board.hexes[h].y); }
SDL_FPoint GameScreen::edgePos(int e) const {
    SDL_FPoint a = vertexPos(g_.board.edges[e].v[0]), b = vertexPos(g_.board.edges[e].v[1]);
    return {(a.x + b.x) / 2, (a.y + b.y) / 2};
}

int GameScreen::humanCount() const {
    int n = 0;
    for (auto& p : g_.players) n += !p.ai;
    return n;
}

int GameScreen::humanActor() const {
    auto w = waitingOn(g_);
    // AI players answer first (discards, trade replies) so humans see results.
    for (int p : w)
        if (g_.players[p].ai) return -1;
    for (int p : w)
        if (!g_.players[p].ai) return p;
    return -1;
}

bool GameScreen::act(const Action& a) {
    if (!apply(g_, a)) {
        app_.audio.play(Sfx::Bad);
        toast_ = "That move isn't allowed right now.";
        toastTime_ = 2.5;
        return false;
    }
    return true;
}

void GameScreen::runAi(double dt) {
    if (g_.phase == Phase::GameOver) return;
    auto w = waitingOn(g_);
    int who = -1;
    for (int p : w)
        if (g_.players[p].ai) {
            who = p;
            break;
        }
    // Any action resets the idle clock for computer proposals.
    if (g_.history.size() != actionsSeen_) {
        actionsSeen_ = g_.history.size();
        proposeTimer_ = 0;
    }
    if (who < 0) {
        aiTimer_ = 0;
        // A person is on turn and free to act: the computer players' trade
        // offers are gathered (see gatherOffers).
        if (g_.phase == Phase::Main && !g_.offer.active && dialog_ == Dialog::None && !passing_ &&
            !g_.players[g_.current].ai)
            gatherOffers(dt);
        return;
    }
    bool quick = g_.offer.active || g_.phase == Phase::Discard;
    aiTimer_ += dt;
    // An Expert thinks ahead on its own turn, a few milliseconds a frame so the
    // screen keeps moving. How much runs per frame never changes what it
    // decides. Thinking starts at once; the move waits for the speed's delay too.
    const Uint64 thinkUntil = SDL_GetTicksNS() + 12000000ull;
    auto think = [&](int p) {
        if (!search_.matches(g_, p)) search_.start(g_, p);
        while (!search_.done() && SDL_GetTicksNS() < thinkUntil) search_.step();
        return search_.done();
    };
    Action prop;
    auto proposalFirst = [&](int p) {
        return g_.phase == Phase::Main && !g_.offer.active && p == g_.current && aiProposalToCurrent(g_, prop);
    };
    if (aiWantsSearch(g_, who) && !proposalFirst(who) && !think(who)) return;
    if (aiTimer_ < aiDelay(app_.settings.aiSpeed, quick)) return;
    aiTimer_ = 0;
    // At instant speed, run a whole AI turn per frame, but stop when a human
    // has to answer something.
    int budget = app_.settings.aiSpeed >= 3 ? 400 : 1;
    while (budget-- > 0) {
        // When the computer on turn is free to act, the others may first propose a trade.
        Action a;
        if (proposalFirst(who)) {
            a = prop;
        } else if (aiWantsSearch(g_, who)) {
            if (!think(who)) return; // not done yet: carry on next frame
            a = search_.result();
            search_.clear();
        } else {
            a = aiChoose(g_, who);
        }
        if (!apply(g_, a)) {
            SDL_Log("AI chose an illegal action (%d) for player %d; ending turn", int(a.type), who);
            if (!apply(g_, mk(Act::CancelOffer, who))) apply(g_, mk(Act::EndTurn, who));
        }
        if (g_.phase == Phase::GameOver) return;
        w = waitingOn(g_);
        who = -1;
        for (int p : w)
            if (g_.players[p].ai) {
                who = p;
                break;
            }
        if (who < 0) return;
    }
}

void GameScreen::updateViewer() {
    if (introActive_) { // the start rolls are public: no "Pass to" screen yet
        passing_ = false;
        return;
    }
    if (replay_) { // every hand is shown; nobody to pass to
        shownViewer_ = -1;
        passing_ = false;
        return;
    }
    int h = humanActor();
    int want = h;
    int humans = humanCount();
    if (want < 0) {
        if (humans == 1) {
            for (size_t p = 0; p < g_.players.size(); ++p)
                if (!g_.players[p].ai) want = static_cast<int>(p);
        } else if (!g_.players[g_.current].ai && g_.phase != Phase::SetupSettlement && g_.phase != Phase::SetupRoad) {
            want = g_.current; // a human's turn, while computers discard or answer
        } else {
            want = -1; // a computer's turn: hide every hand
        }
    }
    if (g_.phase == Phase::GameOver) {
        // With one human, keep their hand up; in hot-seat show none.
        shownViewer_ = -1;
        if (humans == 1)
            for (size_t p = 0; p < g_.players.size(); ++p)
                if (!g_.players[p].ai) shownViewer_ = static_cast<int>(p);
        passing_ = false;
        return;
    }
    if (want != shownViewer_) {
        if (want >= 0 && humans >= 2) {
            passing_ = true;
            passTo_ = want;
            mode_ = Mode::None;
            dialog_ = Dialog::None;
        }
        if (!passing_) shownViewer_ = want;
        if (want < 0) shownViewer_ = -1;
    }
}

void GameScreen::frame(double dt) {
    time_ += dt;
    if (toastTime_ > 0) toastTime_ -= dt;
    if (diceAnim_ > 0) diceAnim_ -= dt;

    // The computer players wait while the pause menu, rules or settings are up.
    if (replay_) {
        if (!app_.settingsOpen()) replayTick(dt);
    } else if (!introActive_ && !passing_ && dialog_ != Dialog::Menu && dialog_ != Dialog::Help &&
               !app_.settingsOpen() && !(dialog_ == Dialog::Trade && proposing_)) {
        runAi(dt);
    }
    for (; !introActive_ && eventsSeen_ < g_.events.size(); ++eventsSeen_) {
        const Event& e = g_.events[eventsSeen_];
        Audio& au = app_.audio;
        switch (e.kind) {
        case Ev::Rolled:
            diceAnim_ = 0.45;
            au.play(Sfx::Dice);
            break;
        case Ev::Built: au.play(Sfx::Build); break;
        case Ev::Traded:
        case Ev::BankTraded: au.play(Sfx::Trade); break;
        case Ev::BoughtDev:
        case Ev::PlayedDev: au.play(Sfx::Card); break;
        case Ev::RobberMoved: au.play(Sfx::Robber); break;
        case Ev::TurnStart:
            if (e.p >= 0 && !g_.players[e.p].ai) au.play(Sfx::Turn);
            break;
        case Ev::Won:
        case Ev::Draw: au.play(Sfx::Win); break;
        default: break;
        }
    }
    if (!replay_ && g_.phase == Phase::GameOver && !lastGameSaved_) {
        lastGameSaved_ = true;
        app_.recordLastGame(g_);
    }
    if (!replay_ && !app_.debugRun && g_.turn != autosavedTurn_ && g_.phase == Phase::PreRoll) {
        autosavedTurn_ = g_.turn;
        app_.save("autosave.txt", g_);
    }
    autoDecline();
    updateViewer();

    const Input& in = app_.in;
    int actor = (!replay_ && !introActive_ && !passing_ && dialog_ != Dialog::Menu && dialog_ != Dialog::Help)
                    ? humanActor()
                    : -1;
    if (actor >= 0 && actor != shownViewer_) actor = -1;

    // Modes follow the phase.
    if (actor >= 0) {
        if (g_.phase == Phase::SetupSettlement) mode_ = Mode::Settlement;
        else if (g_.phase == Phase::SetupRoad || g_.phase == Phase::RoadBuilding) mode_ = Mode::Road;
        else if (g_.phase != Phase::Main) mode_ = Mode::None;
        // A build mode ends once it can't be paid for or placed, e.g. after the last free road.
        else if ((mode_ == Mode::Road && !roadOk(g_, actor)) || (mode_ == Mode::Settlement && !settlementOk(g_, actor)) ||
                 (mode_ == Mode::City && !cityOk(g_, actor)))
            mode_ = Mode::None;
    } else {
        mode_ = Mode::None;
    }
    // Turn-bound dialogs close once they no longer apply.
    if (dialog_ == Dialog::Trade && !proposing_ && (actor < 0 || !canTrade(g_, actor) || g_.offer.active))
        dialog_ = Dialog::None;
    if (dialog_ == Dialog::Trade && proposing_ && viewerWhoMayPropose() < 0) dialog_ = Dialog::None;
    if (dialog_ != Dialog::Trade) proposing_ = false;
    if (!g_.offer.active) countering_ = false;
    if (dialog_ == Dialog::Plenty && (actor < 0 || !canPlayDev(g_, actor, Dev::Plenty))) dialog_ = Dialog::None;
    if (dialog_ == Dialog::Monopoly && (actor < 0 || !canPlayDev(g_, actor, Dev::Monopoly))) dialog_ = Dialog::None;
    if (in.escape && !replay_) { // a replay's Esc is handled by its controls
        if (mode_ != Mode::None && g_.phase == Phase::Main) mode_ = Mode::None;
        else if (dialog_ == Dialog::None) dialog_ = Dialog::Menu;
        else dialog_ = Dialog::None;
    }

    // While the results screen is up it covers everything: the table under it
    // gets no clicks or hover (otherwise a click on a results button would
    // also press the game button beneath it).
    const bool resultsUp = g_.phase == Phase::GameOver && !gameOverClosed_;
    const Input realInput = app_.in;
    if (resultsUp) {
        app_.in.click = app_.in.rclick = false;
        app_.in.mx = app_.in.my = -1000;
    }

    // ---- draw the table
    app_.gfx.image("sea", 0, 0, kScreenW, kScreenH);
    computeLight(actor);
    drawBoard();
    drawRollUnder();
    drawPiecesAndHighlights(actor);
    drawRollOver();
    drawDice();
    drawStatus(actor);
    drawPlayers();
    drawLog();
    drawHand();
    drawButtons(actor);
    if (!panelTip_.empty() && dialog_ == Dialog::None && !passing_) {
        const Input& tin = app_.in;
        Renderer& gfx = app_.gfx;
        float w = 300;
        float th = gfx.textWrapped(panelTip_, 0, 0, w - 20, kWhite, Font::Small, false) + 14;
        float tx = std::min(tin.mx + 14, kScreenW - w - 4), ty = tin.my + 18;
        gfx.panel(tx, ty, w, th, Color{20, 18, 26, 245}, kGold);
        gfx.textWrapped(panelTip_, tx + 10, ty + 7, w - 20, kWhite, Font::Small);
    }
    {
        const Input& hin = app_.in;
        if (std::fabs(hin.mx - hoverX_) > 3 || std::fabs(hin.my - hoverY_) > 3 || hin.click || hin.rclick) {
            hoverX_ = hin.mx;
            hoverY_ = hin.my;
            hoverStill_ = 0;
        } else {
            hoverStill_ += dt;
        }
        bool onMap = hin.mx >= 0 && hin.mx < kRightX - 8 && hin.my > 36 && hin.my < kHandY - 4;
        if (app_.settings.mapPopups && hoverStill_ >= 1.0 && onMap && dialog_ == Dialog::None && !passing_ &&
            !app_.settingsOpen() && !(g_.phase == Phase::GameOver && !gameOverClosed_))
            drawHoverInfo();
    }

    // ---- board clicks
    bool modal = dialog_ != Dialog::None || passing_;
    if (actor >= 0 && !modal && in.click && in.mx < kRightX && in.my < kHandY) {
        if (g_.phase == Phase::MoveRobber) {
            int h = pickHex();
            if (h >= 0) act(mk(Act::MoveRobber, actor, h));
        } else if (mode_ == Mode::Settlement) {
            int v = pickVertex();
            if (v >= 0 && canPlaceSettlement(g_, actor, v)) {
                if (act(mk(Act::PlaceSettlement, actor, v)) && g_.phase == Phase::Main) mode_ = Mode::None;
            }
        } else if (mode_ == Mode::City) {
            int v = pickVertex();
            if (v >= 0 && canBuildCity(g_, actor, v) && act(mk(Act::BuildCity, actor, v))) mode_ = Mode::None;
        } else if (mode_ == Mode::Road) {
            int e = pickEdge();
            if (e >= 0 && canPlaceRoad(g_, actor, e)) {
                bool free = g_.phase != Phase::Main;
                if (act(mk(Act::PlaceRoad, actor, e)) && !free && !canAfford(g_, actor, g_.rules.costRoad))
                    mode_ = Mode::None;
            }
        }
    }
    if (in.rclick && g_.phase == Phase::Main) mode_ = Mode::None;
    if (resultsUp) app_.in = realInput;

    // ---- phase dialogs for the human who must act
    if (!passing_ && dialog_ != Dialog::Menu && dialog_ != Dialog::Help && actor >= 0) {
        if (g_.offer.active) {
            if (actor == g_.offer.from) dialogOfferResult(actor);
            else dialogRespond(actor);
        } else if (g_.phase == Phase::Discard) {
            dialogDiscard(actor);
        } else if (g_.phase == Phase::Steal) {
            dialogSteal(actor);
        } else if (dialog_ == Dialog::Trade) {
            dialogTrade(actor);
        } else if (dialog_ == Dialog::Plenty || dialog_ == Dialog::Monopoly) {
            dialogPickResource(actor, dialog_ == Dialog::Monopoly);
        } else if (dialog_ == Dialog::None && g_.phase == Phase::Main && actor == g_.current) {
            dialogOffers();
        }
    } else if (!passing_ && g_.offer.active && shownViewer_ == g_.offer.from && dialog_ == Dialog::None) {
        dialogOfferResult(-1); // waiting for computer replies
    } else if (!passing_ && dialog_ == Dialog::Trade && proposing_ && viewerWhoMayPropose() >= 0) {
        dialogTrade(viewerWhoMayPropose());
    }
    if (introActive_ && dialog_ != Dialog::Menu && dialog_ != Dialog::Help) dialogIntro(dt);
    if (dialog_ == Dialog::Menu) dialogMenu();
    if (dialog_ == Dialog::Help) dialogHelp();
    if (g_.phase == Phase::GameOver && !gameOverClosed_) dialogGameOver();
    if (passing_) passScreen();

    if (toastTime_ > 0) {
        float w = app_.gfx.textWidth(toast_) + 30;
        app_.gfx.panel(430 - w / 2, 560, w, 34, Color{90, 30, 20, 230}, kGold);
        app_.gfx.textCentered(toast_, 430, 567, kWhite);
    }
}

// ------------------------------------------------------------------- board --

void GameScreen::drawBoard() {
    Renderer& gfx = app_.gfx;
    const float hw = kSqrt3 * R_, hh = 2 * R_;
    // Harbour docks first (under the land).
    for (const Harbor& h : g_.board.harbors) {
        SDL_FPoint hp = scr(h.x, h.y);
        for (int v : g_.board.edges[h.edge].v) {
            SDL_FPoint vp = scr(g_.board.verts[v].x, g_.board.verts[v].y);
            gfx.line(hp.x, hp.y, vp.x, vp.y, 7, Color{70, 48, 28});
            gfx.line(hp.x, hp.y, vp.x, vp.y, 4, Color{150, 108, 64});
        }
    }
    // A sandy rim under the island.
    for (const Hex& h : g_.board.hexes) {
        SDL_FPoint c = scr(h.x, h.y);
        gfx.circle(c.x, c.y, R_ * 1.08f, Color{214, 196, 140, 255});
    }
    for (const Hex& h : g_.board.hexes) {
        SDL_FPoint c = scr(h.x, h.y);
        gfx.image(std::string("hex_") + text::terrainKey(h.terrain), c.x - hw / 2, c.y - hh / 2, hw, hh);
    }
    // Number tokens.
    for (size_t i = 0; i < g_.board.hexes.size(); ++i) {
        const Hex& h = g_.board.hexes[i];
        if (!h.number) continue;
        SDL_FPoint c = scr(h.x, h.y);
        float r = R_ * 0.33f;
        gfx.circle(c.x + 1.5f, c.y + 2, r, Color{0, 0, 0, 90});
        gfx.circle(c.x, c.y, r, kPaper);
        gfx.ring(c.x, c.y, r, 1.5f, Color{120, 96, 60});
        bool hot = h.number == 6 || h.number == 8;
        Color nc = hot ? Color{190, 30, 20} : kInk;
        std::string s = std::to_string(h.number);
        gfx.textCentered(s, c.x, c.y - r * 0.8f, nc, Font::Normal);
        int n = pips(h.number);
        float sp = 4.2f, x0 = c.x - (n - 1) * sp / 2;
        for (int k = 0; k < n; ++k) gfx.circle(x0 + k * sp, c.y + r * 0.52f, 1.5f, nc);
    }
    // The bandit's tile is greyed: it produces nothing while the bandit is there.
    if (g_.robberHex >= 0) {
        const Hex& h = g_.board.hexes[g_.robberHex];
        std::vector<SDL_FPoint> pts;
        for (int k = 0; k < 6; ++k) pts.push_back(scr(g_.board.verts[h.verts[k]].x, g_.board.verts[h.verts[k]].y));
        gfx.polygon(pts, Color{120, 120, 120, 130});
    }
    // Harbour markers.
    for (const Harbor& h : g_.board.harbors) {
        SDL_FPoint hp = scr(h.x, h.y);
        gfx.circle(hp.x, hp.y, 17, Color{30, 50, 80, 230});
        gfx.ring(hp.x, hp.y, 17, 2, kPaper);
        std::string icon = std::string("icon_") + (h.kind == kHarborAny ? "any" : text::resourceKey(h.kind));
        gfx.image(icon, hp.x - 12, hp.y - 12, 24, 24);
        const char* ratio = h.kind == kHarborAny ? "3:1" : "2:1";
        float tw = gfx.textWidth(ratio, Font::Small);
        gfx.fillRect(hp.x - tw / 2 - 3, hp.y + 14, tw + 6, 16, Color{30, 50, 80, 220});
        gfx.textCentered(ratio, hp.x, hp.y + 13, kWhite, Font::Small);
    }
}

// Which tiles the dice point at. After a roll (2-6, 8-12), the tiles with that
// number, but never the bandit's: it pays nothing. After a 7, and whenever the
// bandit is being moved, its tile instead (and, while a player picks where it
// goes, the tile under the mouse). Nothing before the turn's roll.
void GameScreen::computeLight(int actor) {
    litMode_ = 0;
    lit_.assign(g_.board.hexes.size(), 0);
    if (g_.turn == 0 || g_.die1 == 0 || diceAnim_ > 0 || g_.phase == Phase::GameOver) return;
    const bool moving = g_.phase == Phase::MoveRobber || g_.phase == Phase::Steal;
    const bool beforeRoll = g_.phase == Phase::PreRoll ||
                            ((moving || g_.phase == Phase::RoadBuilding) && g_.resumePhase == Phase::PreRoll);
    const int roll = g_.die1 + g_.die2;
    if (moving || (!beforeRoll && roll == 7)) {
        litMode_ = 2;
        if (g_.robberHex >= 0) lit_[g_.robberHex] = 1;
        if (g_.phase == Phase::MoveRobber && actor >= 0 && dialog_ == Dialog::None && !passing_) {
            int h = pickHex();
            if (h >= 0 && h != g_.robberHex) lit_[h] = 1;
        }
        return;
    }
    if (beforeRoll) return;
    litMode_ = 1;
    for (size_t i = 0; i < g_.board.hexes.size(); ++i)
        lit_[i] = g_.board.hexes[i].number == roll && static_cast<int>(i) != g_.robberHex;
}

// A building on a lit tile (after a number roll: one that collects).
bool GameScreen::litVertex(int v) const {
    if (!litMode_) return false;
    for (int h : g_.board.verts[v].hexes)
        if (lit_[h]) return true;
    return false;
}

void GameScreen::drawRollUnder() {
    if (!litMode_) return;
    const int st = app_.settings.rollHighlight;
    Renderer& gfx = app_.gfx;
    const float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(time_) * 4.0f);
    for (size_t i = 0; i < g_.board.hexes.size(); ++i) {
        const Hex& h = g_.board.hexes[i];
        std::vector<SDL_FPoint> pts;
        for (int k = 0; k < 6; ++k) pts.push_back(scr(g_.board.verts[h.verts[k]].x, g_.board.verts[h.verts[k]].y));
        if (!lit_[i]) {
            if (st == 0) gfx.polygon(pts, Color{10, 12, 24, 150}); // spotlight: dim the rest
            continue;
        }
        if (st == 1) gfx.polygon(pts, Color{255, 230, 120, static_cast<Uint8>(40 + 40 * pulse)});
        if (litMode_ == 1) { // the rolled number's token, bigger and gold
            SDL_FPoint c = scr(h.x, h.y);
            const float rr = R_ * 0.37f;
            gfx.circle(c.x, c.y, rr, Color{255, 214, 70});
            gfx.ring(c.x, c.y, rr, 2.5f, Color{120, 70, 10});
            // Digits have no descenders: centre them a little above the line's middle.
            gfx.textCentered(std::to_string(h.number), c.x, c.y - gfx.lineHeight(Font::Big) * 0.56f, Color{60, 30, 0},
                             Font::Big);
        }
    }
}

// Outline styles: the lit tiles' gold border, drawn over the roads (under the buildings).
void GameScreen::drawLitOutline() {
    if (!litMode_ || app_.settings.rollHighlight == 0) return;
    Renderer& gfx = app_.gfx;
    for (size_t i = 0; i < g_.board.hexes.size(); ++i) {
        if (!lit_[i]) continue;
        const Hex& h = g_.board.hexes[i];
        for (int k = 0; k < 6; ++k) {
            const Vertex& A = g_.board.verts[h.verts[k]];
            const Vertex& B = g_.board.verts[h.verts[(k + 1) % 6]];
            SDL_FPoint a = scr(A.x, A.y), b = scr(B.x, B.y);
            gfx.line(a.x, a.y, b.x, b.y, 7, Color{40, 28, 10, 200});
            gfx.line(a.x, a.y, b.x, b.y, 4, Color{255, 215, 60});
        }
    }
}

// Outline + gains: a badge by each building that collects, with the resource
// and how many (2 for a city), edged in the owner's colour.
void GameScreen::drawRollOver() {
    if (litMode_ != 1 || app_.settings.rollHighlight != 2) return;
    Renderer& gfx = app_.gfx;
    for (size_t i = 0; i < g_.board.hexes.size(); ++i) {
        if (!lit_[i]) continue;
        const Hex& h = g_.board.hexes[i];
        const int res = terrainResource(h.terrain);
        if (res < 0) continue;
        SDL_FPoint hc = scr(h.x, h.y);
        for (int k = 0; k < 6; ++k) {
            const int v = h.verts[k];
            if (g_.vertOwner[v] < 0) continue;
            SDL_FPoint p = scr(g_.board.verts[v].x, g_.board.verts[v].y);
            float bx = p.x + (hc.x - p.x) * 0.38f, by = p.y + (hc.y - p.y) * 0.38f - 4;
            gfx.panel(bx - 22, by - 13, 44, 26, Color{25, 22, 30, 235}, playerColor(g_.vertOwner[v]));
            gfx.image(std::string("icon_") + text::resourceKey(res), bx - 19, by - 10, 20, 20);
            gfx.text("+" + std::to_string(g_.vertLevel[v] == 2 ? 2 : 1), bx + 2, by - 9, kWhite, Font::Small);
        }
    }
}

void GameScreen::drawSettlement(SDL_FPoint c, Color col, float s) {
    auto house = [&](float k) {
        return std::vector<SDL_FPoint>{{c.x, c.y - 1.15f * s * k},     {c.x + s * k, c.y - 0.25f * s * k},
                                       {c.x + s * k, c.y + 0.9f * s * k}, {c.x - s * k, c.y + 0.9f * s * k},
                                       {c.x - s * k, c.y - 0.25f * s * k}};
    };
    app_.gfx.polygon(house(1.32f), Color{20, 14, 10});
    app_.gfx.polygon(house(1.0f), col);
}

void GameScreen::drawCity(SDL_FPoint c, Color col, float s) {
    Renderer& gfx = app_.gfx;
    auto body = [&](float k) {
        float o = (k - 1) * s * 0.5f;
        return std::vector<SDL_FPoint>{{c.x - 0.2f * s - o, c.y - 0.2f * s - o},
                                       {c.x + 1.35f * s + o, c.y - 0.2f * s - o},
                                       {c.x + 1.35f * s + o, c.y + 0.95f * s + o},
                                       {c.x - 0.2f * s - o, c.y + 0.95f * s + o}};
    };
    auto tower = [&](float k) {
        float o = (k - 1) * s * 0.5f;
        return std::vector<SDL_FPoint>{{c.x - 0.55f * s, c.y - 1.75f * s - o},
                                       {c.x + 0.2f * s + o, c.y - 0.95f * s},
                                       {c.x + 0.2f * s + o, c.y + 0.95f * s + o},
                                       {c.x - 1.3f * s - o, c.y + 0.95f * s + o},
                                       {c.x - 1.3f * s - o, c.y - 0.95f * s}};
    };
    gfx.polygon(body(1.5f), Color{20, 14, 10});
    gfx.polygon(tower(1.5f), Color{20, 14, 10});
    gfx.polygon(body(1.0f), dim(col, 0.85f));
    gfx.polygon(tower(1.0f), col);
    gfx.fillRect(c.x - 0.7f * s, c.y - 0.6f * s, 0.35f * s, 0.45f * s, Color{30, 24, 18, 200});
}

int GameScreen::pickVertex() const {
    int best = -1;
    float bd = (R_ * 0.32f) * (R_ * 0.32f);
    for (size_t v = 0; v < g_.board.verts.size(); ++v) {
        SDL_FPoint p = scr(g_.board.verts[v].x, g_.board.verts[v].y);
        float dx = p.x - app_.in.mx, dy = p.y - app_.in.my, d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            best = static_cast<int>(v);
        }
    }
    return best;
}

int GameScreen::pickEdge() const {
    int best = -1;
    float bd = (R_ * 0.3f) * (R_ * 0.3f);
    for (size_t e = 0; e < g_.board.edges.size(); ++e) {
        const Edge& E = g_.board.edges[e];
        SDL_FPoint a = scr(g_.board.verts[E.v[0]].x, g_.board.verts[E.v[0]].y);
        SDL_FPoint b = scr(g_.board.verts[E.v[1]].x, g_.board.verts[E.v[1]].y);
        float mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2;
        float dx = mx - app_.in.mx, dy = my - app_.in.my, d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            best = static_cast<int>(e);
        }
    }
    return best;
}

int GameScreen::pickHex() const {
    int best = -1;
    float bd = (R_ * 0.85f) * (R_ * 0.85f);
    for (size_t h = 0; h < g_.board.hexes.size(); ++h) {
        SDL_FPoint p = scr(g_.board.hexes[h].x, g_.board.hexes[h].y);
        float dx = p.x - app_.in.mx, dy = p.y - app_.in.my, d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            best = static_cast<int>(h);
        }
    }
    return best;
}

void GameScreen::drawPiecesAndHighlights(int actor) {
    Renderer& gfx = app_.gfx;
    float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(time_) * 6.0f);
    bool modal = dialog_ != Dialog::None || passing_;

    // Hovering a player's "Road" shows their longest road in gold, and rings in
    // red each corner where another player's building breaks one of their roads.
    if (roadShown_ >= 0 && roadShown_ < static_cast<int>(g_.players.size())) {
        const int p = roadShown_;
        for (int e : longestRoadEdges(g_, p)) {
            SDL_FPoint a = vertexPos(g_.board.edges[e].v[0]), b = vertexPos(g_.board.edges[e].v[1]);
            gfx.line(a.x, a.y, b.x, b.y, 14, Color{255, 220, 90, static_cast<Uint8>(110 + 90 * pulse)});
        }
        for (size_t v = 0; v < g_.board.verts.size(); ++v) {
            if (g_.vertOwner[v] < 0 || g_.vertOwner[v] == p) continue;
            int mine = 0;
            for (int e : g_.board.verts[v].edges) mine += g_.edgeOwner[e] == p;
            if (mine >= 2) {
                SDL_FPoint c = vertexPos(static_cast<int>(v));
                gfx.ring(c.x, c.y, R_ * 0.36f, 4, Color{235, 50, 40, 230});
            }
        }
    }

    // Robber target highlight.
    if (actor >= 0 && g_.phase == Phase::MoveRobber && !modal) {
        int hov = pickHex();
        for (size_t h = 0; h < g_.board.hexes.size(); ++h) {
            if (static_cast<int>(h) == g_.robberHex) continue;
            SDL_FPoint c = scr(g_.board.hexes[h].x, g_.board.hexes[h].y);
            if (static_cast<int>(h) == hov) gfx.circle(c.x, c.y, R_ * 0.6f, Color{255, 220, 80, 110});
            gfx.ring(c.x, c.y, R_ * 0.55f, 3, Color{255, 230, 120, static_cast<Uint8>(120 * pulse + 60)});
        }
    }

    // Roads. In the spotlight they and the buildings that collect nothing are dimmed.
    const bool spot = litMode_ && app_.settings.rollHighlight == 0;
    int hovE = (actor >= 0 && mode_ == Mode::Road && !modal) ? pickEdge() : -1;
    for (size_t e = 0; e < g_.board.edges.size(); ++e) {
        const Edge& E = g_.board.edges[e];
        SDL_FPoint a = scr(g_.board.verts[E.v[0]].x, g_.board.verts[E.v[0]].y);
        SDL_FPoint b = scr(g_.board.verts[E.v[1]].x, g_.board.verts[E.v[1]].y);
        float k = 0.17f;
        SDL_FPoint a2{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k}, b2{b.x + (a.x - b.x) * k, b.y + (a.y - b.y) * k};
        int o = g_.edgeOwner[e];
        if (o >= 0) {
            gfx.line(a2.x, a2.y, b2.x, b2.y, R_ * 0.2f, Color{20, 14, 10});
            gfx.line(a2.x, a2.y, b2.x, b2.y, R_ * 0.13f, spot ? dim(playerColor(o), 0.45f) : playerColor(o));
        } else if (actor >= 0 && mode_ == Mode::Road && !modal && canPlaceRoad(g_, actor, static_cast<int>(e))) {
            bool hov = static_cast<int>(e) == hovE;
            Color c = hov ? playerColor(actor) : Color{255, 255, 255, static_cast<Uint8>(90 + 110 * pulse)};
            gfx.line(a2.x, a2.y, b2.x, b2.y, hov ? R_ * 0.15f : 5.0f, c);
        }
    }

    drawLitOutline();

    // Buildings and placement spots.
    int hovV = (actor >= 0 && (mode_ == Mode::Settlement || mode_ == Mode::City) && !modal) ? pickVertex() : -1;
    for (size_t v = 0; v < g_.board.verts.size(); ++v) {
        SDL_FPoint p = scr(g_.board.verts[v].x, g_.board.verts[v].y);
        int o = g_.vertOwner[v];
        int vi = static_cast<int>(v);
        if (o >= 0) {
            bool cityHere = g_.vertLevel[v] == 2;
            bool upgrade = actor >= 0 && mode_ == Mode::City && canBuildCity(g_, actor, vi);
            if (upgrade) gfx.ring(p.x, p.y, R_ * 0.36f, 3, Color{255, 240, 140, static_cast<Uint8>(100 + 150 * pulse)});
            // In the spotlight, the buildings that collect (or that the bandit hits) are
            // drawn bigger, the others dimmed.
            const bool collects = spot && litVertex(vi); // or, after a 7, is next to the bandit
            Color pc = spot && !litVertex(vi) ? dim(playerColor(o), 0.45f) : playerColor(o);
            const float size = R_ * (collects ? 0.27f : 0.2f);
            if (cityHere) drawCity(p, pc, size);
            else drawSettlement(p, pc, size);
            if (upgrade && vi == hovV) drawCity(p, alpha(playerColor(o), 160), R_ * 0.2f);
        } else if (actor >= 0 && mode_ == Mode::Settlement && !modal && canPlaceSettlement(g_, actor, vi)) {
            if (vi == hovV) drawSettlement(p, alpha(playerColor(actor), 200), R_ * 0.2f);
            else gfx.circle(p.x, p.y, 6.5f, Color{255, 255, 255, static_cast<Uint8>(110 + 120 * pulse)});
        }
    }

    // The bandit.
    if (g_.robberHex >= 0) {
        const Hex& h = g_.board.hexes[g_.robberHex];
        SDL_FPoint c = scr(h.x, h.y);
        float w = R_ * 0.62f, hh = R_ * 0.86f;
        float x = c.x - (h.number ? R_ * 0.92f : w / 2), y = c.y - hh * 0.62f;
        gfx.circle(x + w / 2, y + hh * 0.95f, w * 0.38f, Color{0, 0, 0, 80});
        gfx.image("robber", x, y, w, hh);
    }
}

// ------------------------------------------------------------------ panels --

void GameScreen::drawStatus(int actor) {
    Renderer& gfx = app_.gfx;
    gfx.fillRect(0, 0, kRightX - 8, 34, Color{20, 18, 26, 200});
    std::string msg;
    const std::string cur = g_.players[g_.current].name;
    auto who = [&](int p) { return p >= 0 ? g_.players[p].name : std::string("?"); };
    switch (g_.phase) {
    case Phase::SetupSettlement:
        msg = who(waitingOn(g_)[0]) + ": place a starting settlement" +
              (g_.setupStep >= static_cast<int>(g_.players.size()) ? " (this one collects resources)" : "");
        break;
    case Phase::SetupRoad: msg = who(waitingOn(g_)[0]) + ": place a road next to it"; break;
    case Phase::PreRoll: msg = cur + ": roll the dice"; break;
    case Phase::Discard: msg = "A 7! Players holding " + std::to_string(g_.rules.handLimit + 1) + " or more cards discard half"; break;
    case Phase::MoveRobber: msg = cur + ": move the " + text::robber() + " to another hex"; break;
    case Phase::Steal: msg = cur + ": choose whom to rob"; break;
    case Phase::RoadBuilding: msg = cur + ": place " + std::to_string(g_.freeRoads) + " free road(s)"; break;
    case Phase::Main:
        if (g_.offer.active && g_.offer.from != g_.current) msg = who(g_.offer.from) + " proposes a trade to " + cur;
        else if (g_.offer.active) msg = cur + " is trading";
        else if (actor >= 0 && mode_ == Mode::Road) msg = "Click a path to build a road (right-click to cancel)";
        else if (actor >= 0 && mode_ == Mode::Settlement) msg = "Click a spot to build a settlement";
        else if (actor >= 0 && mode_ == Mode::City) msg = "Click one of your settlements to upgrade it";
        else if (search_.started() && !search_.done() && search_.matches(g_, g_.current))
            msg = cur + " is thinking... " + std::to_string(static_cast<int>(search_.progress() * 100)) + "%";
        else msg = cur + ": trade and build, then end the turn";
        break;
    case Phase::GameOver: msg = g_.winner >= 0 ? who(g_.winner) + " has won!" : "The game is a draw: nobody can score any more"; break;
    }
    if (introActive_) msg = "Who goes first? Everyone rolls two dice";
    if (replay_) msg = "Replay - " + msg;
    gfx.text(msg, 12, 7, kWhite, Font::Normal);
    std::string right = g_.turn == 0 ? std::string("Set-up") : "Turn " + std::to_string(g_.turn);
    gfx.text(right, kRightX - 20 - gfx.textWidth(right, Font::Small), 9, kGold, Font::Small);
}

void GameScreen::drawDice() {
    if (g_.die1 == 0) return;
    Renderer& gfx = app_.gfx;
    int faces[2] = {g_.die1, g_.die2};
    if (diceAnim_ > 0) {
        faces[0] = 1 + static_cast<int>(time_ * 37) % 6;
        faces[1] = 1 + static_cast<int>(time_ * 23 + 3) % 6;
    }
    for (int d = 0; d < 2; ++d) {
        float x = 16 + d * 50, y = 46, s = 42;
        gfx.fillRect(x + 2, y + 3, s, s, Color{0, 0, 0, 90});
        gfx.panel(x, y, s, s, d == 0 ? Color{246, 236, 210} : Color{200, 60, 44}, Color{60, 40, 20});
        Color pc = d == 0 ? kInk : kWhite;
        static const int layout[7][9] = {{0}, {0, 0, 0, 0, 1, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 1},
                                         {1, 0, 0, 0, 1, 0, 0, 0, 1}, {1, 0, 1, 0, 0, 0, 1, 0, 1},
                                         {1, 0, 1, 0, 1, 0, 1, 0, 1}, {1, 0, 1, 1, 0, 1, 1, 0, 1}};
        for (int i = 0; i < 9; ++i)
            if (layout[faces[d]][i]) gfx.circle(x + 9 + (i % 3) * 12, y + 9 + (i / 3) * 12, 4, pc);
    }
    if (diceAnim_ <= 0) {
        int sum = g_.die1 + g_.die2;
        gfx.text("= " + std::to_string(sum), 118, 55, sum == 7 ? Color{255, 120, 90} : kWhite, Font::Big);
    }
}

void GameScreen::drawCost(const Hand& cost, float x, float y) {
    float px = x;
    for (int r = 0; r < kNumRes; ++r)
        for (int k = 0; k < cost[r]; ++k) {
            app_.gfx.image(std::string("icon_") + text::resourceKey(r), px, y, 14, 14);
            px += 12;
        }
}

void GameScreen::drawPlayers() {
    Renderer& gfx = app_.gfx;
    const int n = static_cast<int>(g_.players.size());
    float y = 8;
    gfx.text(std::string("Dev cards left: ") + std::to_string(g_.devDeck.size()), kRightX + 6, y, kGold, Font::Small);
    y = 30;
    const Input& in = app_.in;
    std::string tip;
    int roadHover = -1;
    // In order of play: whoever went first at the top, then round the table.
    // (While the start rolls are shown, in seat order: nobody has won them yet.)
    const int top = introActive_ ? 0 : g_.firstPlayer;
    for (int i = 0; i < n; ++i) {
        const int p = (top + i) % n;
        const Player& P = g_.players[p];
        float h = 78;
        bool cur = p == g_.current && g_.phase != Phase::GameOver && !introActive_;
        gfx.panel(kRightX, y, kRightW, h, cur ? Color{60, 50, 40, 235} : kPanel, cur ? kGold : Color{90, 80, 70});
        gfx.fillRect(kRightX + 1, y + 1, 8, h - 2, playerColor(p));
        bool mine = p == shownViewer_ || g_.phase == Phase::GameOver || seeAll();
        int vp = mine ? totalVp(g_, p) : publicVp(g_, p);
        gfx.text(P.name, kRightX + 18, y + 6, kWhite, Font::Normal);
        // Beside the name: what the player is doing right now, or who they are.
        {
            std::string sub;
            Color sc{190, 180, 160};
            if (g_.phase == Phase::Discard && g_.discardOwed[p] > 0) {
                sub = "discarding...";
                sc = Color{255, 150, 120};
            } else if (g_.offer.active && (g_.offer.targets & (1u << p))) {
                int r = g_.offer.reply[p];
                sub = r == 0 ? "thinking..." : r == 2 ? "counter-offer" : r > 0 ? "accepts" : "declines";
                sc = r > 0 ? Color{140, 240, 140} : Color{230, 200, 180};
            } else if (P.ai) {
                sub = std::string("computer, ") + aiLevelName(P.aiLevel);
            }
            if (!sub.empty()) gfx.text(sub, kRightX + 26 + gfx.textWidth(P.name), y + 9, sc, Font::Small);
        }
        std::string vps = std::to_string(vp);
        gfx.text(vps, kRightX + kRightW - 16 - gfx.textWidth(vps, Font::Big), y + 4, kGold, Font::Big);
        gfx.text("points", kRightX + kRightW - 60, y + 40, Color{200, 190, 170}, Font::Small);

        float x = kRightX + 18, ly = y + 32;
        gfx.image("card_back", x, ly, 15, 21);
        gfx.text(std::to_string(total(P.res)), x + 19, ly + 2, kWhite, Font::Small);
        int devs = 0;
        for (int d = 0; d < kNumDev; ++d) devs += P.dev[d];
        gfx.image("card_knight", x + 46, ly, 15, 21, Color{150, 150, 190});
        gfx.text(std::to_string(devs), x + 65, ly + 2, kWhite, Font::Small);
        gfx.text("Rangers " + std::to_string(P.knights), x + 92, ly + 2, Color{210, 200, 230}, Font::Small);
        gfx.text("Road " + std::to_string(P.roadLength), x + 172, ly + 2, Color{230, 210, 180}, Font::Small);
        {
            int nr = total(P.res);
            if (in.in(x - 2, ly - 2, 44, 25))
                tip = P.name + " holds " + std::to_string(nr) + (nr == 1 ? " resource card" : " resource cards") +
                      ". These count when a 7 is rolled: anyone holding more than " +
                      std::to_string(g_.rules.handLimit) + " discards half.";
            else if (in.in(x + 44, ly - 2, 44, 25))
                tip = P.name + " holds " + std::to_string(devs) + (devs == 1 ? " development card" : " development cards") +
                      ". These never count when a 7 is rolled.";
            else if (in.in(x + 90, ly - 2, 78, 25))
                tip = std::to_string(P.knights) + " Rangers played. The " + text::largestArmy() + " needs at least " +
                      std::to_string(g_.rules.largestArmyMin) + ", and more than anyone else.";
            else if (in.in(x + 170, ly - 2, 70, 25))
            {
                tip = "Longest continuous road: " + std::to_string(P.roadLength) + " (shown in gold on the board). " +
                      "Branches don't add to it, and another player's settlement or city breaks a road where it " +
                      "stands (ringed in red). The " + text::longestRoad() + " needs at least " +
                      std::to_string(g_.rules.longestRoadMin) + ", and more than anyone else.";
                roadHover = p;
            }
        }
        // Pieces left to build: road, settlement, city, each in the player's colour.
        {
            const Color col = playerColor(p), dark{20, 14, 10};
            float px = x, py = y + 65;
            gfx.line(px, py + 3, px + 14, py - 3, 7, dark);
            gfx.line(px, py + 3, px + 14, py - 3, 4, col);
            gfx.text(std::to_string(P.roadsLeft), px + 18, y + 56, kWhite, Font::Small);
            px += 44;
            drawSettlement({px + 2, py}, col, 5.5f);
            gfx.text(std::to_string(P.settlementsLeft), px + 12, y + 56, kWhite, Font::Small);
            px += 34;
            drawCity({px, py + 1}, col, 5.0f);
            gfx.text(std::to_string(P.citiesLeft), px + 12, y + 56, kWhite, Font::Small);
            if (in.in(x - 4, y + 54, 124, 21))
                tip = P.name + " has " + std::to_string(P.roadsLeft) + (P.roadsLeft == 1 ? " road, " : " roads, ") +
                      std::to_string(P.settlementsLeft) + (P.settlementsLeft == 1 ? " settlement and " : " settlements and ") +
                      std::to_string(P.citiesLeft) + (P.citiesLeft == 1 ? " city" : " cities") +
                      " left to build (of " + std::to_string(g_.rules.maxRoads) + ", " +
                      std::to_string(g_.rules.maxSettlements) + " and " + std::to_string(g_.rules.maxCities) +
                      "). A city takes the place of a settlement, which goes back to be built again.";
        }
        float bx = x + 132;
        if (g_.longestRoadOwner == p) {
            gfx.panel(bx, y + 56, 104, 17, Color{140, 90, 30}, kGold);
            gfx.textCentered(text::longestRoad(), bx + 52, y + 56, kWhite, Font::Small);
            bx += 110;
        }
        if (g_.largestArmyOwner == p) {
            gfx.panel(bx, y + 56, 110, 17, Color{80, 50, 120}, kGold);
            gfx.textCentered(text::largestArmy(), bx + 55, y + 56, kWhite, Font::Small);
        }
        y += h + 6;
    }
    panelTip_ = tip; // drawn last, over the log
    roadShown_ = roadHover;
}

int GameScreen::logOwner() const {
    if (replay_ || humanCount() == 0) return -1;
    if (shownViewer_ >= 0) return shownViewer_;
    if (lastViewer_ >= 0) return lastViewer_;
    for (size_t p = 0; p < g_.players.size(); ++p) // before anyone's view was shown: the first human
        if (!g_.players[p].ai) return static_cast<int>(p);
    return -1;
}

void GameScreen::drawLog() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const int n = static_cast<int>(g_.players.size());
    float top = 30 + n * 84.0f, bottom = 562;
    gfx.panel(kRightX, top, kRightW, bottom - top, Color{20, 18, 24, 210}, Color{90, 80, 70});
    if (shownViewer_ >= 0) lastViewer_ = shownViewer_;
    // Two tabs, All and Mine, for a human player's own lines; L switches.
    const int owner = logOwner();
    if (owner != logOwnerShown_) { // hot-seat: the Mine tab is now another player's
        logScroll_[1] = 0;
        logOwnerShown_ = owner;
    }
    const bool covered = offersCover_; // set again by dialogOffers, drawn after the log
    offersCover_ = false;
    if (owner >= 0) {
        bool free = dialog_ == Dialog::None && !passing_ && !covered &&
                    !(g_.phase == Phase::GameOver && !gameOverClosed_);
        bool mine = app_.settings.logMine;
        if (gfx.button(in, kRightX + 6, top + 5, 56, 22, "All", free, !mine, Font::Small)) mine = false;
        if (gfx.button(in, kRightX + 66, top + 5, 56, 22, "Mine", free, mine, Font::Small)) mine = true;
        if (free && in.key == SDLK_L) mine = !mine;
        if (mine != app_.settings.logMine) {
            app_.settings.logMine = mine;
            app_.saveSettings();
        }
        top += 28;
    }
    const int tab = owner >= 0 && app_.settings.logMine ? 1 : 0;
    // The entries this tab shows, oldest first.
    std::vector<size_t> shown;
    for (size_t i = 0; i < g_.events.size(); ++i)
        if (!introHides(i) && (tab == 0 || text::concerns(g_, i, owner))) shown.push_back(i);
    const int count = static_cast<int>(shown.size());
    // The mouse wheel scrolls back through older entries; while scrolled back,
    // the view stays put as new entries arrive.
    int& scroll = logScroll_[tab];
    if (logEvents_ > g_.events.size()) logScroll_[0] = logScroll_[1] = 0; // a replay stepped back
    else if (scroll > 0) scroll += count - logSeen_[tab];
    logEvents_ = g_.events.size();
    logSeen_[tab] = count;
    if (in.wheel != 0 && in.in(kRightX, top, kRightW, bottom - top)) scroll += in.wheel > 0 ? 3 : -3;
    scroll = std::clamp(scroll, 0, std::max(0, count - 1));
    if (scroll > 0) bottom -= 18; // room for the "newer" hint
    // Plain words in one colour; each name (with its 's) on a box of its
    // player's colour, in white, or black on the white player's box.
    const Color plain{225, 220, 210};
    const int viewer = seeAll() ? text::kSeeAll : shownViewer_;
    auto runsFor = [&](const Event& e) {
        std::vector<TextRun> out;
        int boxed = -1; // the player whose box the last run is on
        for (const text::Run& r : text::describeRuns(g_, e, viewer)) {
            if (r.player >= 0) {
                Color bg = playerColor(r.player);
                bool light = bg.r + bg.g + bg.b > 600;
                out.push_back({r.s, light ? Color{0, 0, 0} : Color{255, 255, 255}, bg});
                boxed = r.player;
                continue;
            }
            std::string rest = r.s;
            if (boxed >= 0 && rest.compare(0, 2, "'s") == 0) { // "Grace's turn": the 's goes in the box
                out.back().s += "'s";
                rest.erase(0, 2);
            }
            if (!rest.empty()) out.push_back({rest, plain});
            boxed = -1;
        }
        return out;
    };
    // Newest at the bottom; walk back until the box is full.
    const float wrapW = kRightW - 16, avail = bottom - top - 10;
    float used = 0;
    std::vector<std::pair<std::vector<TextRun>, float>> lines;
    for (int k = count - 1 - scroll; k >= 0 && used < avail; --k) {
        std::vector<TextRun> runs = runsFor(g_.events[shown[k]]);
        float h = gfx.textRunsWrapped(runs, 0, 0, wrapW, Font::Small, false);
        used += h;
        if (used > avail) break;
        lines.push_back({std::move(runs), h});
    }
    float y = bottom - 6;
    for (auto& [runs, h] : lines) {
        y -= h;
        gfx.textRunsWrapped(runs, kRightX + 8, y, wrapW, Font::Small);
    }
    if (tab == 1 && count == 0)
        gfx.textCentered("Nothing about " + g_.players[owner].name + " yet.", kRightX + kRightW / 2, top + 12, plain,
                         Font::Small);
    if (scroll > 0)
        gfx.textCentered("scrolled back: wheel down for newer", kRightX + kRightW / 2, bottom, kGold, Font::Small);
}

void GameScreen::drawHand() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    gfx.panel(6, kHandY - 4, kRightX - 16, kScreenH - kHandY - 2, Color{24, 20, 28, 220}, Color{90, 80, 70});
    // With nothing to hide (all computers, or a replay), show whoever's turn it is.
    int p = seeAll() ? (g_.phase == Phase::GameOver && g_.winner >= 0 ? g_.winner : g_.current) : shownViewer_;
    if (p < 0) {
        gfx.textCentered(g_.phase == Phase::GameOver ? "Game over." : "Hands are hidden while the computer plays.",
                         (kRightX - 16) / 2, kHandY + 38,
                         Color{200, 190, 170});
        return;
    }
    const Player& P = g_.players[p];
    gfx.text(P.name + "'s hand", 14, kHandY, playerColor(p), Font::Small);
    for (int r = 0; r < kNumRes; ++r) {
        float x = 14 + r * 62, y = kHandY + 18;
        bool has = P.res[r] > 0;
        gfx.image(std::string("card_") + text::resourceKey(r), x, y, 56, 80, has ? Color{255, 255, 255} : Color{90, 90, 90});
        gfx.circle(x + 50, y + 6, 11, has ? Color{200, 50, 40} : Color{70, 70, 70});
        gfx.textCentered(std::to_string(P.res[r]), x + 50, y - 3, kWhite, Font::Normal);
    }
    // Development cards, grouped by kind.
    float x = 340;
    std::string tip;
    for (int d = 0; d < kNumDev; ++d) {
        if (P.dev[d] == 0) continue;
        float y = kHandY + 18;
        Dev dv = static_cast<Dev>(d);
        bool playable = !replay_ && canPlayDev(g_, p, dv) && humanActor() == p && !passing_ && dialog_ == Dialog::None;
        bool hover = in.in(x, y, 56, 80);
        gfx.image(std::string("card_") + text::devKey(dv), x, y - (hover && playable ? 6 : 0), 56, 80);
        if (playable) gfx.rect(x - 1, y - 1 - (hover ? 6 : 0), 58, 82, kGold);
        gfx.circle(x + 50, y + 6, 11, Color{70, 50, 120});
        gfx.textCentered(std::to_string(P.dev[d]), x + 50, y - 3, kWhite, Font::Normal);
        if (P.devNew[d] > 0) gfx.text("new", x + 4, y + 62, Color{255, 230, 120}, Font::Small);
        if (hover) tip = std::string(text::dev(dv)) + ": " + text::devHelp(dv);
        if (hover && playable && in.click) {
            if (dv == Dev::Plenty) {
                dialog_ = Dialog::Plenty;
                pickA_ = -1;
            } else if (dv == Dev::Monopoly) {
                dialog_ = Dialog::Monopoly;
            } else if (dv == Dev::Knight) {
                act(mk(Act::PlayKnight, p));
            } else if (dv == Dev::RoadBuilding) {
                act(mk(Act::PlayRoadBuilding, p));
            }
        }
        x += 62;
    }
    // Title cards (Longest Trail, Largest Patrol), worth 2 points each.
    auto title = [&](const char* name, const std::string& help, Color c) {
        float y = kHandY + 18;
        bool hover = in.in(x, y, 76, 80);
        gfx.panel(x, y, 76, 80, c, kGold);
        gfx.textWrapped(name, x + 6, y + 6, 66, kWhite, Font::Small);
        gfx.textCentered("+2", x + 38, y + 50, kGold, Font::Normal);
        if (hover) tip = std::string(name) + ": " + help;
        x += 82;
    };
    if (g_.longestRoadOwner == p)
        title(text::longestRoad(), "the longest continuous road of at least " +
                                       std::to_string(g_.rules.longestRoadMin) + ". Worth 2 points.",
              Color{140, 90, 30});
    if (g_.largestArmyOwner == p)
        title(text::largestArmy(), "the most Rangers played, at least " + std::to_string(g_.rules.largestArmyMin) +
                                       ". Worth 2 points.",
              Color{80, 50, 120});
    if (!tip.empty()) {
        float w = std::min(520.0f, gfx.textWidth(tip, Font::Small) + 20);
        float h = gfx.textWrapped(tip, 0, 0, w - 20, kWhite, Font::Small, false) + 12;
        gfx.panel(330, kHandY - h - 8, w, h, Color{20, 18, 26, 240}, kGold);
        gfx.textWrapped(tip, 340, kHandY - h - 2, w - 20, kWhite, Font::Small);
    }
}

// What is under the mouse on the map, and what it costs to build if it can be built.
void GameScreen::drawHoverInfo() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const Board& B = g_.board;
    std::string head;
    std::vector<std::string> lines;
    const Hand* cost = nullptr;
    std::string costLabel;
    auto who = [&](int p) { return g_.players[p].name; };
    auto cap = [](std::string t) {
        if (!t.empty() && t[0] >= 'a' && t[0] <= 'z') t[0] = static_cast<char>(t[0] - 'a' + 'A');
        return t;
    };
    auto hexLine = [&](int h) {
        const Hex& H = B.hexes[h];
        int r = terrainResource(H.terrain);
        std::string s = text::terrain(H.terrain);
        if (r < 0) return s + ": produces nothing";
        s += ": " + std::string(text::resource(r)) + " on " + std::to_string(H.number);
        if (h == g_.robberHex) s += " (blocked by the " + std::string(text::robber()) + ")";
        return s;
    };

    int harbor = -1;
    for (size_t i = 0; i < B.harbors.size(); ++i) {
        SDL_FPoint hp = scr(B.harbors[i].x, B.harbors[i].y);
        if ((hp.x - in.mx) * (hp.x - in.mx) + (hp.y - in.my) * (hp.y - in.my) < 20 * 20) harbor = static_cast<int>(i);
    }
    int v = harbor < 0 ? pickVertex() : -1;
    int e = harbor < 0 && v < 0 ? pickEdge() : -1;
    int h = harbor < 0 && v < 0 && e < 0 ? pickHex() : -1;

    if (harbor >= 0) {
        int kind = B.harbors[harbor].kind;
        head = std::string(text::harbor(kind)) + " harbour";
        lines.push_back(kind == kHarborAny ? "Trade 3 of any one resource for 1 of your choice."
                                           : "Trade 2 " + std::string(text::resource(kind)) + " for 1 of your choice.");
        lines.push_back("Build on either of its two corners to use it.");
    } else if (v >= 0) {
        int owner = g_.vertOwner[v], level = g_.vertLevel[v];
        if (level == 0) {
            head = "Building spot";
            bool crowded = false;
            for (int n : B.verts[v].adj)
                if (g_.vertLevel[n] > 0) crowded = true;
            for (int hx : B.verts[v].hexes) lines.push_back(hexLine(hx));
            if (B.verts[v].harbor >= 0) lines.push_back(std::string("Harbour: ") + text::harbor(B.verts[v].harbor));
            if (crowded) {
                lines.push_back("Too close to another building: nothing can be built here.");
            } else {
                lines.push_back("Needs one of your roads to reach it.");
                cost = &g_.rules.costSettlement;
                costLabel = cap(text::settlement()) + ":";
            }
        } else {
            bool city = level == 2;
            head = who(owner) + "'s " + (city ? text::city() : text::settlement());
            lines.push_back(city ? "2 points. Collects 2 cards when these roll:" : "1 point. Collects 1 card when these roll:");
            for (int hx : B.verts[v].hexes) lines.push_back(hexLine(hx));
            if (B.verts[v].harbor >= 0) lines.push_back(std::string("Harbour: ") + text::harbor(B.verts[v].harbor));
            if (!city) {
                cost = &g_.rules.costCity;
                costLabel = std::string("Upgrade to a ") + text::city() + ":";
            }
        }
    } else if (e >= 0) {
        int owner = g_.edgeOwner[e];
        if (owner >= 0) {
            head = who(owner) + "'s " + text::road();
            lines.push_back(who(owner) + "'s longest road: " + std::to_string(g_.players[owner].roadLength) + ".");
        } else {
            head = "Empty path";
            lines.push_back("A road here must join one of your roads or buildings.");
            cost = &g_.rules.costRoad;
            costLabel = cap(text::road()) + ":";
        }
    } else if (h >= 0) {
        const Hex& H = B.hexes[h];
        head = text::terrain(H.terrain);
        int r = terrainResource(H.terrain);
        if (r < 0) {
            lines.push_back("Produces nothing.");
        } else {
            lines.push_back("Produces " + std::string(text::resource(r)) + " when " + std::to_string(H.number) +
                            " is rolled (" + std::to_string(pips(H.number)) + " chances in 36).");
        }
        if (h == g_.robberHex) lines.push_back("The " + std::string(text::robber()) + " is here: it produces nothing.");
        std::string built;
        for (int vx : H.verts)
            if (g_.vertLevel[vx] > 0) {
                if (!built.empty()) built += ", ";
                built += who(g_.vertOwner[vx]) + (g_.vertLevel[vx] == 2 ? " (city)" : "");
            }
        lines.push_back(built.empty() ? "Nobody has built on it." : "Built on by: " + built + ".");
    } else {
        return;
    }

    // Size the box.
    const float w = 300, pad = 10;
    float hgt = pad + gfx.lineHeight(Font::Normal) + 4;
    for (auto& l : lines) hgt += gfx.textWrapped(l, 0, 0, w - 2 * pad, kWhite, Font::Small, false);
    int cards = 0;
    if (cost)
        for (int r = 0; r < kNumRes; ++r) cards += (*cost)[r];
    if (cost) hgt += 8 + gfx.lineHeight(Font::Small) + 44;
    hgt += pad;
    float x = in.mx + 18, y = in.my + 18;
    if (x + w > kRightX - 10) x = in.mx - 18 - w;
    if (y + hgt > kHandY - 6) y = std::max(38.0f, in.my - 18 - hgt);
    x = std::max(4.0f, x);

    gfx.panel(x, y, w, hgt, Color{20, 18, 26, 240}, kGold);
    float ty = y + pad;
    gfx.text(head, x + pad, ty, kGold, Font::Normal);
    ty += gfx.lineHeight(Font::Normal) + 4;
    for (auto& l : lines) ty += gfx.textWrapped(l, x + pad, ty, w - 2 * pad, kWhite, Font::Small);
    if (cost) {
        ty += 8;
        gfx.text(costLabel, x + pad, ty, Color{220, 210, 190}, Font::Small);
        ty += gfx.lineHeight(Font::Small);
        float cx = x + pad;
        for (int r = 0; r < kNumRes; ++r)
            for (int k = 0; k < (*cost)[r]; ++k) {
                gfx.image(std::string("card_") + text::resourceKey(r), cx, ty, 29, 41);
                cx += 33;
            }
    }
    (void)cards;
}

void GameScreen::drawButtons(int actor) {
    if (replay_) {
        drawReplayControls();
        return;
    }
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    bool free = actor >= 0 && dialog_ == Dialog::None && !passing_ && !g_.offer.active;
    bool main = free && g_.phase == Phase::Main && actor == g_.current;
    float x0 = kRightX, y0 = 570, w = 130, h = 44, gap = 7;
    auto at = [&](int col, int row, float& x, float& y) {
        x = x0 + col * (w + gap);
        y = y0 + row * (h + gap);
    };
    float x, y;

    at(0, 0, x, y);
    if (g_.phase == Phase::GameOver) {
        if (gfx.button(in, x, y, w, h, "Results", gameOverClosed_)) gameOverClosed_ = false;
    } else if (gfx.button(in, x, y, w, h, "Roll dice", free && g_.phase == Phase::PreRoll && actor == g_.current) ||
        (free && g_.phase == Phase::PreRoll && actor == g_.current && in.key == SDLK_SPACE))
        act(mk(Act::Roll, actor));
    at(1, 0, x, y);
    const int proposer = actor < 0 ? viewerWhoMayPropose() : -1;
    if (proposer >= 0 && dialog_ == Dialog::None) {
        // Someone else's turn: you may propose a trade to them.
        if (gfx.button(in, x, y, w, h, "Propose trade")) {
            dialog_ = Dialog::Trade;
            proposing_ = true;
            give_ = get_ = Hand{};
            targets_ = 1u << g_.current;
        }
    } else if (gfx.button(in, x, y, w, h, "Trade", main && canTrade(g_, actor))) {
        dialog_ = Dialog::Trade;
        give_ = get_ = Hand{};
        targets_ = 0;
        for (size_t q = 0; q < g_.players.size(); ++q)
            if (static_cast<int>(q) != actor) targets_ |= 1u << q;
        bankGive_ = bankGet_ = -1;
    }
    at(2, 0, x, y);
    if (gfx.button(in, x, y, w, h, "End turn", main) || (main && in.key == SDLK_RETURN)) {
        mode_ = Mode::None;
        act(mk(Act::EndTurn, actor));
    }

    struct B {
        const char* label;
        Mode mode;
        Hand cost;
        bool ok;
    };
    B builds[3] = {
        {"Road", Mode::Road, g_.rules.costRoad, main && roadOk(g_, actor)},
        {"Settlement", Mode::Settlement, g_.rules.costSettlement, main && settlementOk(g_, actor)},
        {"City", Mode::City, g_.rules.costCity, main && cityOk(g_, actor)},
    };
    for (int i = 0; i < 3; ++i) {
        at(i, 1, x, y);
        bool sel = mode_ == builds[i].mode && main;
        if (gfx.button(in, x, y - 6, w, h, "", builds[i].ok, sel)) mode_ = sel ? Mode::None : builds[i].mode;
        gfx.textCentered(builds[i].label, x + w / 2, y - 2, builds[i].ok ? kWhite : Color{150, 142, 130}, Font::Small);
        Hand c = builds[i].cost;
        drawCost(c, x + w / 2 - total(c) * 6.0f, y + 17);
    }
    at(0, 2, x, y);
    bool canBuy = main && canAfford(g_, actor, g_.rules.costDev) && !g_.devDeck.empty();
    if (gfx.button(in, x, y - 12, w, h, "", canBuy)) act(mk(Act::BuyDev, actor));
    gfx.textCentered("Dev card", x + w / 2, y - 8, canBuy ? kWhite : Color{150, 142, 130}, Font::Small);
    drawCost(g_.rules.costDev, x + w / 2 - 18, y + 11);
    at(1, 2, x, y);
    if (gfx.button(in, x, y - 12, w, h, "Rules", !passing_)) {
        dialog_ = Dialog::Help;
        helpScroll_ = 0;
    }
    at(2, 2, x, y);
    if (gfx.button(in, x, y - 12, w, h, "Menu", !passing_)) dialog_ = Dialog::Menu;
}

// ----------------------------------------------------------------- dialogs --

bool GameScreen::resourceStepper(float x, float y, int r, int& value, int max, int held) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    bool changed = false;
    // Greyed out when there is nothing to choose: none of that kind in hand.
    bool none = (held >= 0 ? held == 0 : max == 0) && value == 0;
    gfx.image(std::string("card_") + text::resourceKey(r), x, y, 42, 60, none ? Color{90, 90, 90} : Color{255, 255, 255});
    gfx.textCentered(std::to_string(value), x + 21, y + 62, none ? Color{140, 130, 120} : kWhite, Font::Normal);
    if (gfx.button(in, x - 2, y + 86, 22, 22, "-", value > 0, false, Font::Small)) {
        --value;
        changed = true;
    }
    if (gfx.button(in, x + 22, y + 86, 22, 22, "+", value < max, false, Font::Small)) {
        ++value;
        changed = true;
    }
    if (in.in(x, y, 42, 60)) {
        if (in.click && value < max) ++value, changed = true;
        if (in.rclick && value > 0) --value, changed = true;
    }
    return changed;
}

void GameScreen::dialogDiscard(int p) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const Player& P = g_.players[p];
    int owed = g_.discardOwed[p];
    float w = 420, h = 230, x = 430 - w / 2, y = 200;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.textCentered(P.name + ": discard " + std::to_string(owed) + " cards", x + w / 2, y + 10, kGold, Font::Normal);
    for (int r = 0; r < kNumRes; ++r) discard_[r] = std::min(discard_[r], P.res[r]);
    for (int r = 0; r < kNumRes; ++r) {
        // + only while more are owed and you have more of that kind.
        int left = owed - total(discard_);
        resourceStepper(x + 30 + r * 75, y + 44, r, discard_[r], std::min(P.res[r], discard_[r] + std::max(0, left)), P.res[r]);
    }
    int sel = total(discard_);
    std::string s = "Selected " + std::to_string(sel) + " of " + std::to_string(owed);
    gfx.text(s, x + 20, y + h - 36, sel == owed ? Color{150, 240, 150} : kWhite, Font::Small);
    if (gfx.button(in, x + w - 140, y + h - 44, 120, 34, "Discard", sel == owed)) {
        Action a = mk(Act::Discard, p);
        a.h1 = discard_;
        if (act(a)) discard_ = Hand{};
    }
}

void GameScreen::dialogSteal(int p) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    float w = 360, h = 70 + 44.0f * g_.stealCandidates.size(), x = 430 - w / 2, y = 220;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.textCentered("Rob which player?", x + w / 2, y + 10, kGold, Font::Normal);
    float by = y + 46;
    for (int q : g_.stealCandidates) {
        std::string label = g_.players[q].name + " (" + std::to_string(total(g_.players[q].res)) + " cards)";
        if (gfx.button(in, x + 30, by, w - 60, 36, label)) act(mk(Act::Steal, p, q));
        gfx.fillRect(x + 34, by + 4, 6, 28, playerColor(q));
        by += 44;
    }
}

// The human who may propose a trade to the player on turn right now: the
// person at the screen, when it is someone else's turn, in the Main phase,
// with no offer open (others may only trade with the player on turn).
int GameScreen::viewerWhoMayPropose() const {
    if (replay_ || passing_ || g_.phase != Phase::Main || g_.offer.active) return -1;
    int v = shownViewer_;
    if (v < 0 || v == g_.current || g_.players[v].ai) return -1;
    if (!canTrade(g_, g_.current) || g_.proposalsThisTurn[v] >= g_.rules.proposalsPerTurn) return -1;
    return v;
}

// With Auto-decline on, a human asked for cards they don't hold declines at
// once (before any hand-over screen), with a note saying so.
void GameScreen::dialogIntro(double dt) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const int n = static_cast<int>(g_.players.size());
    const int count = static_cast<int>(intro_.size());
    const bool done = introShown_ >= count;
    const int round = done ? intro_.back().round : intro_[static_cast<size_t>(introShown_)].round;
    // Each player's latest roll shown so far (and its round).
    std::vector<int> shownAt(static_cast<size_t>(n), -1);
    for (int k = 0; k < introShown_; ++k) shownAt[static_cast<size_t>(intro_[static_cast<size_t>(k)].p)] = k;
    // Who rolls in this round (the rest are out).
    std::vector<bool> inRound(static_cast<size_t>(n), false);
    for (const IntroRoll& r : intro_)
        if (r.round == round) inRound[static_cast<size_t>(r.p)] = true;

    // The next roll: a person clicks to roll; a computer player rolls after a moment.
    const int speed = std::clamp(app_.settings.aiSpeed, 0, 3);
    const double tumble = std::array<double, 4>{0.9, 0.7, 0.45, 0.25}[static_cast<size_t>(speed)];
    const double pause = std::array<double, 4>{0.6, 0.4, 0.2, 0.05}[static_cast<size_t>(speed)];
    const IntroRoll* next = done ? nullptr : &intro_[static_cast<size_t>(introShown_)];
    const bool personNext = next && !g_.players[static_cast<size_t>(next->p)].ai;
    introTimer_ += dt;
    if (next && !introRolling_ && !personNext && introTimer_ >= pause) {
        introRolling_ = true;
        introTimer_ = 0;
        app_.audio.play(Sfx::Dice);
    }
    if (introRolling_ && introTimer_ >= tumble) {
        introRolling_ = false;
        introTimer_ = 0;
        ++introShown_;
    }

    gfx.fillRect(0, 0, kRightX - 8, kScreenH, Color{0, 0, 0, 110});
    const float w = 560, rowH = 58, h = 150 + n * rowH, x = 430 - w / 2, y = 330 - h / 2;
    gfx.panel(x, y, w, h, Color{30, 26, 36, 250}, kPanelEdge);
    gfx.textCentered("Who goes first?", x + w / 2, y + 12, kGold, Font::Big);
    std::string sub = "Everyone rolls two dice: the highest roll goes first.";
    if (round > 0 && !done) {
        std::string names;
        for (int p = 0; p < n; ++p)
            if (inRound[static_cast<size_t>(p)])
                names += (names.empty() ? "" : " and ") + g_.players[static_cast<size_t>(p)].name;
        sub = "A tie! " + names + " roll again.";
    }
    gfx.textCentered(sub, x + w / 2, y + 56, Color{220, 210, 190}, Font::Small);

    auto die = [&](float dx, float dy, int face, bool live) {
        const float s = 38;
        gfx.fillRect(dx + 2, dy + 3, s, s, Color{0, 0, 0, 90});
        gfx.panel(dx, dy, s, s, live ? Color{246, 236, 210} : Color{150, 144, 130}, Color{60, 40, 20});
        static const int pips[7][6][2] = {{}, {{1, 1}}, {{0, 0}, {2, 2}}, {{0, 0}, {1, 1}, {2, 2}},
                                          {{0, 0}, {2, 0}, {0, 2}, {2, 2}}, {{0, 0}, {2, 0}, {1, 1}, {0, 2}, {2, 2}},
                                          {{0, 0}, {2, 0}, {0, 1}, {2, 1}, {0, 2}, {2, 2}}};
        for (int k = 0; k < face; ++k)
            gfx.fillRect(dx + 7 + pips[face][k][0] * 10, dy + 7 + pips[face][k][1] * 10, 6, 6, Color{40, 30, 20});
    };
    for (int p = 0; p < n; ++p) {
        const float ry = y + 84 + p * rowH;
        const bool out = !inRound[static_cast<size_t>(p)];
        gfx.fillRect(x + 20, ry + 4, 8, rowH - 12, playerColor(p));
        const Player& P = g_.players[static_cast<size_t>(p)];
        gfx.text(P.name, x + 38, ry + 6, out ? Color{150, 140, 130} : kWhite, Font::Normal);
        gfx.text(P.ai ? "computer" : "you", x + 38, ry + 30, Color{170, 160, 150}, Font::Small);
        const float dx = x + 250;
        const int k = shownAt[static_cast<size_t>(p)];
        if (next && next->p == p && introRolling_) {
            // Tumbling.
            die(dx, ry + 4, 1 + static_cast<int>(time_ * 37) % 6, true);
            die(dx + 46, ry + 4, 1 + static_cast<int>(time_ * 23 + 3) % 6, true);
        } else if (next && next->p == p && personNext) {
            if (gfx.button(in, dx, ry + 6, 150, 36, "Roll dice", true, true) || in.key == SDLK_SPACE) {
                introRolling_ = true;
                introTimer_ = 0;
                app_.audio.play(Sfx::Dice);
            }
        } else if (k >= 0) {
            const IntroRoll& r = intro_[static_cast<size_t>(k)];
            const bool live = r.round == round; // (out in an earlier round: greyed)
            die(dx, ry + 4, r.die1, live);
            die(dx + 46, ry + 4, r.total - r.die1, live);
            gfx.text("= " + std::to_string(r.total), dx + 96, ry + 8, live ? kGold : Color{150, 140, 130}, Font::Normal);
        } else if (!out) {
            gfx.text("waiting to roll", dx, ry + 14, Color{170, 160, 150}, Font::Small);
        }
        if (done && p == g_.firstPlayer)
            gfx.text("goes first!", x + w - 130, ry + 12, Color{150, 240, 150}, Font::Normal);
    }
    if (done) {
        if (gfx.button(in, x + w / 2 - 80, y + h - 54, 160, 40, "Start") || in.key == SDLK_SPACE || in.enter) {
            introActive_ = false;
            app_.audio.play(Sfx::Turn);
        }
    }
}

void GameScreen::gatherOffers(double dt) {
    const int mode = app_.settings.aiOffers;
    if (replay_ || mode == 0 || offersTurn_ == g_.turn) return;
    if (mode == 2) { // after a pause (any action restarts the clock)
        proposeTimer_ += dt;
        if (proposeTimer_ <= 1.5) return;
    }
    offersTurn_ = g_.turn;
    offers_.clear();
    offerTab_ = 0;
    offersHidden_ = false;
    const int n = static_cast<int>(g_.players.size());
    for (int k = 1; k < n; ++k) {
        Action a;
        // (Offers asking for cards you don't hold are never shown.)
        if (aiPropose(g_, (g_.current + k) % n, a) && covers(g_.players[g_.current].res, a.h2)) offers_.push_back(a);
    }
    if (!offers_.empty()) app_.audio.play(Sfx::Trade);
}

// Drops offers that no longer stand: the turn moved on, the computer player
// no longer holds what it offered, or you no longer hold what it asks for
// (declined for you, with a note). Several offers can be accepted in a turn.
void GameScreen::pruneOffers() {
    if (offers_.empty()) return;
    if (offersTurn_ != g_.turn || g_.phase != Phase::Main || g_.players[g_.current].ai) {
        offers_.clear();
        return;
    }
    if (g_.offer.active) return; // a trade is under way: look again once it is done
    const Hand& mine = g_.players[g_.current].res;
    std::string declined;
    offers_.erase(std::remove_if(offers_.begin(), offers_.end(),
                                 [&](const Action& a) {
                                     if (!covers(g_.players[a.player].res, a.h1)) return true;
                                     if (covers(mine, a.h2)) return false;
                                     declined += (declined.empty() ? "" : ", ") + g_.players[a.player].name;
                                     return true;
                                 }),
                  offers_.end());
    if (!declined.empty()) {
        toast_ = "Declined " + declined + "'s offer: you no longer have the cards asked for.";
        toastTime_ = 3.0;
    }
    offerTab_ = std::clamp(offerTab_, 0, std::max(0, static_cast<int>(offers_.size()) - 1));
}

void GameScreen::dialogOffers() {
    pruneOffers();
    if (offers_.empty()) return;
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const int n = static_cast<int>(g_.players.size());
    const float x = kRightX, w = kRightW, top = 30 + n * 84.0f, h = 562 - top;
    const std::string count = std::to_string(offers_.size());
    if (offersHidden_) {
        if (gfx.button(in, x + w - 170, top + 6, 160, 30, "Trade offers (" + count + ")", true, true, Font::Small))
            offersHidden_ = false;
        return;
    }
    offersCover_ = true;
    gfx.fillRect(x, top, w, h, Color{30, 26, 36}); // solid: it covers the log
    gfx.panel(x, top, w, h, Color{30, 26, 36, 255}, kPanelEdge);
    gfx.text(offers_.size() == 1 ? "Trade offer" : count + " trade offers", x + 12, top + 8, kGold, Font::Normal);
    if (gfx.button(in, x + w - 76, top + 6, 66, 26, "Hide", true, false, Font::Small)) offersHidden_ = true;
    for (size_t i = 0; i < offers_.size(); ++i) {
        const int q = offers_[i].player;
        if (gfx.button(in, x + 12 + static_cast<float>(i) * 128, top + 38, 120, 28, g_.players[q].name, true,
                       static_cast<int>(i) == offerTab_, Font::Small))
            offerTab_ = static_cast<int>(i);
        gfx.fillRect(x + 12 + static_cast<float>(i) * 128, top + 62, 120, 4, playerColor(q));
    }
    const Action off = offers_[static_cast<size_t>(offerTab_)];
    const int me = g_.current;
    gfx.text("You get:  " + text::handText(off.h1), x + 14, top + 78, Color{150, 240, 150});
    gfx.text("You give: " + text::handText(off.h2), x + 14, top + 104, Color{255, 180, 160});
    const bool can = covers(g_.players[me].res, off.h2);
    if (!can) gfx.text("You don't have those cards.", x + 14, top + 130, Color{255, 150, 120}, Font::Small);
    const float by = top + h - 44;
    auto take = [&]() { offers_.erase(offers_.begin() + offerTab_); };
    if (gfx.button(in, x + 12, by, 112, 34, "Accept", can, false, Font::Small)) {
        take();
        if (apply(g_, off)) act(mk(Act::Respond, me, 1)); // the computer player then completes it
    }
    if (gfx.button(in, x + 132, by, 140, 34, "Counter-offer", true, false, Font::Small)) {
        take();
        if (apply(g_, off)) { // the usual counter-offer window takes over
            countering_ = true;
            give_ = off.h2;
            get_ = off.h1;
        }
    }
    if (gfx.button(in, x + w - 124, by, 112, 34, "Decline", true, false, Font::Small)) take();
}

void GameScreen::autoDecline() {
    if (replay_ || !app_.settings.autoDecline || !g_.offer.active) return;
    const TradeOffer& o = g_.offer;
    for (size_t i = 0; i < g_.players.size(); ++i) {
        const int p = static_cast<int>(i);
        if (g_.players[i].ai || p == o.from || !(o.targets & (1u << p)) || o.reply[i] != 0) continue;
        if (covers(g_.players[i].res, o.want)) continue;
        const std::string from = g_.players[o.from].name;
        if (!apply(g_, mk(Act::Respond, p, 0))) continue;
        toast_ = (humanCount() > 1 ? g_.players[i].name + " declined " : std::string("Declined ")) + from +
                 "'s offer: not enough cards.";
        toastTime_ = 3.0;
        if (!g_.offer.active) break;
    }
}

void GameScreen::dialogRespond(int p) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const TradeOffer& o = g_.offer;
    const Player& P = g_.players[p];
    if (countering_) {
        // Write a counter-offer: what you would give, and what you want instead.
        float w = 460, h = 420, x = 430 - w / 2, y = 100;
        gfx.panel(x, y, w, h, kPanel, kPanelEdge);
        gfx.textCentered("Counter-offer to " + g_.players[o.from].name, x + w / 2, y + 10, kGold, Font::Normal);
        gfx.text("You want:", x + 24, y + 44, kWhite, Font::Small);
        for (int r = 0; r < kNumRes; ++r)
            if (resourceStepper(x + 24 + r * 84, y + 66, r, get_[r], 9) && get_[r] > 0) give_[r] = 0;
        gfx.text("You give:", x + 24, y + 186, kWhite, Font::Small);
        for (int r = 0; r < kNumRes; ++r) {
            give_[r] = std::min(give_[r], P.res[r]);
            if (resourceStepper(x + 24 + r * 84, y + 208, r, give_[r], P.res[r]) && give_[r] > 0) get_[r] = 0;
        }
        Action c = mk(Act::Respond, p, 2);
        c.h1 = give_;
        c.h2 = get_;
        if (gfx.button(in, x + 40, y + h - 52, 170, 38, "Send counter-offer", isLegal(g_, c))) {
            countering_ = false;
            act(c);
        }
        if (gfx.button(in, x + w - 200, y + h - 52, 160, 38, "Back")) countering_ = false;
        return;
    }
    float w = 520, h = 200, x = 430 - w / 2, y = 210;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.textCentered(g_.players[o.from].name + (o.from == g_.current ? " offers you a trade" : " proposes a trade"),
                     x + w / 2, y + 10, kGold, Font::Normal);
    gfx.text("You get:  " + text::handText(o.give), x + 24, y + 50, Color{150, 240, 150});
    gfx.text("You give: " + text::handText(o.want), x + 24, y + 80, Color{255, 180, 160});
    bool can = covers(P.res, o.want);
    if (!can) gfx.text("You don't have those cards.", x + 24, y + 112, Color{255, 150, 120}, Font::Small);
    if (gfx.button(in, x + 24, y + h - 52, 150, 38, "Accept", can)) act(mk(Act::Respond, p, 1));
    if (gfx.button(in, x + 185, y + h - 52, 150, 38, "Counter-offer")) {
        countering_ = true;
        give_ = o.want;
        get_ = o.give;
    }
    if (gfx.button(in, x + w - 174, y + h - 52, 150, 38, "Decline")) act(mk(Act::Respond, p, 0));
}

void GameScreen::dialogOfferResult(int p) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const TradeOffer& o = g_.offer;
    int n = static_cast<int>(g_.players.size());
    float w = 520, h = 150 + 52.0f * (n - 1), x = 430 - w / 2, y = 160;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.textCentered(o.from == g_.current ? std::string("Your offer")
                                          : "Your proposal to " + g_.players[g_.current].name,
                     x + w / 2, y + 10, kGold, Font::Normal);
    gfx.text("Give: " + text::handText(o.give), x + 24, y + 42, Color{255, 180, 160}, Font::Small);
    gfx.text("Want: " + text::handText(o.want), x + 24, y + 62, Color{150, 240, 150}, Font::Small);
    float by = y + 90;
    for (int i = 0; i < n; ++i) {
        const int q = (g_.firstPlayer + i) % n; // in order of play, as on the right
        if (q == o.from) continue;
        bool asked = o.targets & (1u << q);
        if (!asked && o.from != g_.current) continue; // a proposal goes to one player only
        int r = o.reply[q];
        std::string st = !asked ? "not asked" : r == 0 ? "thinking..." : r == 2 ? "counter-offer:" : r > 0 ? "accepts" : "declines";
        gfx.fillRect(x + 24, by + 6, 6, 40, playerColor(q));
        gfx.text(g_.players[q].name + ": " + st, x + 38, by + 4, kWhite, Font::Small);
        if (r == 2)
            gfx.text("gives " + text::handText(o.counterGive[q]) + " for " + text::handText(o.counterWant[q]), x + 38,
                     by + 24, Color{240, 220, 150}, Font::Small);
        if (r == 1 && p >= 0 && gfx.button(in, x + w - 170, by + 4, 146, 36, "Trade")) {
            act(mk(Act::ConfirmTrade, p, q));
            return;
        }
        if (r == 2 && p >= 0) {
            Action take = mk(Act::ConfirmTrade, p, q, 1);
            if (gfx.button(in, x + w - 170, by + 4, 146, 36, "Accept counter", isLegal(g_, take))) {
                act(take);
                return;
            }
        }
        by += 52;
    }
    if (p >= 0 || shownViewer_ == o.from) {
        if (gfx.button(in, x + w / 2 - 80, y + h - 48, 160, 36, o.from == g_.current ? "Cancel offer" : "Withdraw", p >= 0))
            act(mk(Act::CancelOffer, o.from));
    }
}

void GameScreen::dialogTrade(int p) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const Player& P = g_.players[p];
    const int n = static_cast<int>(g_.players.size());
    float w = 760, h = 470, x = 430 - w / 2, y = 80;
    gfx.panel(x, y, w, h, Color{30, 26, 36, 245}, kPanelEdge);
    gfx.textCentered(proposing_ ? "Propose a trade to " + g_.players[g_.current].name : std::string("Trade"), x + w / 2,
                     y + 8, kGold, Font::Big);
    if (proposing_) targets_ = 1u << g_.current; // proposals go to the player on turn

    // Players.
    gfx.text("With players - you want:", x + 20, y + 52, kWhite, Font::Small);
    for (int r = 0; r < kNumRes; ++r)
        if (resourceStepper(x + 24 + r * 66, y + 74, r, get_[r], 9) && get_[r] > 0) give_[r] = 0;
    gfx.text("you give:", x + 20, y + 190, kWhite, Font::Small);
    for (int r = 0; r < kNumRes; ++r) {
        give_[r] = std::min(give_[r], P.res[r]);
        if (resourceStepper(x + 24 + r * 66, y + 212, r, give_[r], P.res[r]) && give_[r] > 0) get_[r] = 0;
    }
    if (!proposing_) {
        gfx.text("Ask:", x + 20, y + 336, kWhite, Font::Small);
        float tx = x + 56;
        for (int i = 0; i < n; ++i) {
            const int q = (g_.firstPlayer + i) % n; // in order of play, as on the right
            if (q == p) continue;
            bool on = targets_ & (1u << q);
            if (gfx.button(in, tx, y + 330, 92, 28, g_.players[q].name, true, on, Font::Small)) targets_ ^= 1u << q;
            tx += 98;
        }
    } else {
        gfx.textWrapped("While it's another player's turn you may only trade with them.", x + 20, y + 330, 340,
                        Color{190, 180, 160}, Font::Small);
    }
    Action offer = mk(Act::Offer, p, static_cast<int>(targets_));
    offer.h1 = give_;
    offer.h2 = get_;
    if (gfx.button(in, x + 20, y + 372, 160, 36, proposing_ ? "Propose" : "Make offer", isLegal(g_, offer))) {
        if (act(offer)) dialog_ = Dialog::None;
    }

    if (proposing_) { // no bank trades off-turn
        if (gfx.button(in, x + w - 140, y + h - 50, 120, 36, "Close")) dialog_ = Dialog::None;
        return;
    }

    // Bank and harbours.
    float bx = x + 380;
    gfx.line(bx - 14, y + 52, bx - 14, y + h - 20, 1, Color{120, 100, 80});
    gfx.text("With the bank - give:", bx, y + 52, kWhite, Font::Small);
    for (int r = 0; r < kNumRes; ++r) {
        int ratio = bankRatio(g_, p, r);
        float cx = bx + r * 72;
        bool ok = P.res[r] >= ratio;
        if (gfx.button(in, cx, y + 74, 64, 78, "", ok, bankGive_ == r)) bankGive_ = r;
        gfx.image(std::string("card_") + text::resourceKey(r), cx + 11, y + 76, 42, 60, ok ? Color{255, 255, 255} : Color{100, 100, 100});
        gfx.textCentered(std::to_string(ratio) + ":1", cx + 32, y + 134, ok ? kGold : Color{140, 130, 120}, Font::Small);
    }
    gfx.text("take:", bx, y + 172, kWhite, Font::Small);
    for (int r = 0; r < kNumRes; ++r) {
        float cx = bx + r * 72;
        bool ok = g_.bank[r] > 0 && r != bankGive_;
        if (gfx.button(in, cx, y + 194, 64, 78, "", ok, bankGet_ == r)) bankGet_ = r;
        gfx.image(std::string("card_") + text::resourceKey(r), cx + 11, y + 196, 42, 60, ok ? Color{255, 255, 255} : Color{100, 100, 100});
        gfx.textCentered(std::to_string(g_.bank[r]) + " left", cx + 32, y + 254, Color{190, 180, 160}, Font::Small);
    }
    Action bank = mk(Act::BankTrade, p, bankGive_, bankGet_);
    std::string label = "Trade with bank";
    if (bankGive_ >= 0) label = "Give " + std::to_string(bankRatio(g_, p, bankGive_)) + " for 1";
    if (gfx.button(in, bx, y + 290, 200, 36, label, bankGive_ >= 0 && bankGet_ >= 0 && isLegal(g_, bank))) act(bank);
    gfx.textWrapped("Harbours: a building on a 3:1 harbour trades any 3 of a kind; on a 2:1 harbour, 2 of its resource.",
                    bx, y + 340, 340, Color{190, 180, 160}, Font::Small);

    if (gfx.button(in, x + w - 140, y + h - 50, 120, 36, "Close")) dialog_ = Dialog::None;
}

void GameScreen::dialogPickResource(int p, bool monopoly) {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    float w = 460, h = 210, x = 430 - w / 2, y = 200;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    std::string title = monopoly ? "Market Corner: name a resource"
                                 : (pickA_ < 0 ? "Good Harvest: pick the first resource" : "Good Harvest: pick the second");
    gfx.textCentered(title, x + w / 2, y + 10, kGold, Font::Normal);
    for (int r = 0; r < kNumRes; ++r) {
        float cx = x + 30 + r * 82;
        bool ok = monopoly || g_.bank[r] > (pickA_ == r ? 1 : 0);
        if (gfx.button(in, cx, y + 50, 70, 96, "", ok, pickA_ == r)) {
            if (monopoly) {
                if (act(mk(Act::PlayMonopoly, p, r))) dialog_ = Dialog::None;
            } else if (pickA_ < 0) {
                pickA_ = r;
            } else {
                if (act(mk(Act::PlayPlenty, p, pickA_, r))) dialog_ = Dialog::None;
                pickA_ = -1;
            }
        }
        gfx.image(std::string("card_") + text::resourceKey(r), cx + 7, y + 54, 56, 80);
        gfx.textCentered(text::resource(r), cx + 35, y + 148, kWhite, Font::Small);
    }
    if (gfx.button(in, x + w - 130, y + h - 44, 110, 32, "Cancel")) {
        dialog_ = Dialog::None;
        pickA_ = -1;
    }
}

void GameScreen::dialogMenu() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    gfx.fillRect(0, 0, kScreenW, kScreenH, Color{0, 0, 0, 120});
    float w = 300, h = 350, x = 640 - w / 2, y = 170;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.textCentered("Paused", x + w / 2, y + 12, kGold, Font::Big);
    if (gfx.button(in, x + 40, y + 70, w - 80, 40, "Resume")) dialog_ = Dialog::None;
    if (gfx.button(in, x + 40, y + 120, w - 80, 40, "Save game")) {
        toast_ = app_.save("save.txt", g_) ? "Game saved." : "Could not save the game.";
        toastTime_ = 2.5;
        dialog_ = Dialog::None;
    }
    if (gfx.button(in, x + 40, y + 170, w - 80, 40, "Settings")) {
        dialog_ = Dialog::None;
        app_.openSettings();
        return;
    }
    if (gfx.button(in, x + 40, y + 220, w - 80, 40, "Quit to menu")) {
        app_.save("autosave.txt", g_);
        app_.toMenu();
        return;
    }
    if (gfx.button(in, x + 40, y + 270, w - 80, 40, "Quit game")) {
        app_.save("autosave.txt", g_);
        app_.requestQuit();
    }
}

void GameScreen::dialogHelp() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    gfx.fillRect(0, 0, kScreenW, kScreenH, Color{0, 0, 0, 140});
    if (!rulesPanel(gfx, in, helpScroll_)) dialog_ = Dialog::None;
}

// The results: who won (or a draw), each player's score broken down, and
// every card they hold, hidden ones included. Stays up until a button is used.
void GameScreen::dialogGameOver() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    const int n = static_cast<int>(g_.players.size());
    gfx.fillRect(0, 0, kScreenW, kScreenH, Color{0, 0, 0, 170});
    const float rowH = 128, w = 1180, h = 118 + rowH * n + 62, x = (kScreenW - w) / 2, y = (kScreenH - h) / 2;
    gfx.panel(x, y, w, h, Color{30, 24, 18, 248}, kGold);
    gfx.textCentered(g_.winner >= 0 ? g_.players[g_.winner].name + " wins!" : std::string("A draw!"), x + w / 2, y + 12,
                     kGold, Font::Big);
    gfx.textCentered(g_.winner >= 0 ? "with " + std::to_string(totalVp(g_, g_.winner)) + " points, on turn " +
                                          std::to_string(g_.turn)
                                    : std::string("Nobody can score any more points."),
                     x + w / 2, y + 52, kWhite, Font::Small);

    // Winner first, then by points.
    std::vector<int> order;
    for (int p = 0; p < n; ++p) order.push_back(p);
    std::stable_sort(order.begin(), order.end(), [&](int a2, int b2) {
        if ((a2 == g_.winner) != (b2 == g_.winner)) return a2 == g_.winner;
        return totalVp(g_, a2) > totalVp(g_, b2);
    });
    float ry = y + 84;
    for (int p : order) {
        const Player& P = g_.players[p];
        gfx.panel(x + 16, ry, w - 32, rowH - 8, p == g_.winner ? Color{70, 52, 28, 240} : Color{40, 34, 44, 230},
                  p == g_.winner ? kGold : Color{90, 80, 70});
        gfx.fillRect(x + 17, ry + 1, 8, rowH - 10, playerColor(p));
        gfx.text(P.name, x + 36, ry + 8, kWhite, Font::Normal);
        if (P.ai)
            gfx.text(std::string("computer, ") + aiLevelName(P.aiLevel), x + 44 + gfx.textWidth(P.name), ry + 11,
                     Color{190, 180, 160}, Font::Small);
        std::string pts = std::to_string(totalVp(g_, p));
        gfx.text(pts, x + 440 - gfx.textWidth(pts, Font::Big), ry + 4, kGold, Font::Big);
        gfx.text("points", x + 448, ry + 16, Color{200, 190, 170}, Font::Small);

        // Where the points came from.
        int settlements = 0, cities = 0;
        for (size_t v = 0; v < g_.vertOwner.size(); ++v)
            if (g_.vertOwner[v] == p) (g_.vertLevel[v] == 2 ? cities : settlements)++;
        const int landmarks = P.dev[int(Dev::VictoryPoint)];
        std::vector<std::string> parts;
        auto add = [&](int count, const char* one, const char* many, int each) {
            if (count > 0)
                parts.push_back(std::to_string(count) + " " + (count == 1 ? one : many) + " = " +
                                std::to_string(count * each));
        };
        add(settlements, "settlement", "settlements", 1);
        add(cities, "city", "cities", 2);
        if (g_.longestRoadOwner == p) parts.push_back(std::string(text::longestRoad()) + " = " + std::to_string(g_.rules.bonusVp));
        if (g_.largestArmyOwner == p) parts.push_back(std::string(text::largestArmy()) + " = " + std::to_string(g_.rules.bonusVp));
        add(landmarks, "Landmark card", "Landmark cards", 1);
        std::string line;
        for (size_t i = 0; i < parts.size(); ++i) line += (i ? "   +   " : "") + parts[i];
        gfx.textWrapped(line.empty() ? std::string("no points") : line, x + 36, ry + 44, 470, Color{240, 225, 190},
                        Font::Small);
        auto count = [](int k, const char* one, const char* many) { return std::to_string(k) + " " + (k == 1 ? one : many); };
        gfx.text("Longest road " + std::to_string(P.roadLength) + ",  Rangers played " + std::to_string(P.knights) +
                     ",  pieces left: " + count(P.roadsLeft, "road", "roads") + ", " +
                     count(P.settlementsLeft, "settlement", "settlements") + ", " + count(P.citiesLeft, "city", "cities"),
                 x + 36, ry + 92, Color{180, 170, 155}, Font::Small);

        // Every card in hand, hidden ones included.
        float cx = x + 540, cy = ry + 26;
        gfx.text("Resource cards", cx, ry + 6, Color{200, 190, 170}, Font::Small);
        for (int r = 0; r < kNumRes; ++r) {
            bool has = P.res[r] > 0;
            gfx.image(std::string("card_") + text::resourceKey(r), cx, cy, 42, 60, has ? Color{255, 255, 255} : Color{80, 80, 80});
            gfx.circle(cx + 37, cy + 5, 10, has ? Color{200, 50, 40} : Color{70, 70, 70});
            gfx.textCentered(std::to_string(P.res[r]), cx + 37, cy - 4, kWhite, Font::Small);
            cx += 48;
        }
        cx += 22;
        gfx.text("Development cards (not played)", cx, ry + 6, Color{200, 190, 170}, Font::Small);
        for (int d = 0; d < kNumDev; ++d) {
            bool has = P.dev[d] > 0;
            gfx.image(std::string("card_") + text::devKey(static_cast<Dev>(d)), cx, cy, 42, 60,
                      has ? Color{255, 255, 255} : Color{80, 80, 80});
            gfx.circle(cx + 37, cy + 5, 10, has ? Color{70, 50, 120} : Color{70, 70, 70});
            gfx.textCentered(std::to_string(P.dev[d]), cx + 37, cy - 4, kWhite, Font::Small);
            if (in.in(cx, cy, 42, 60)) gfx.text(text::dev(static_cast<Dev>(d)), cx, cy + 64, kWhite, Font::Small);
            cx += 48;
        }
        ry += rowH;
    }

    float by = y + h - 52;
    if (gfx.button(in, x + 30, by, 200, 40, "Back to menu")) {
        app_.toMenu();
        return;
    }
    if (gfx.button(in, x + w / 2 - 100, by, 200, 40, replay_ ? "Watch again" : "Watch replay")) {
        if (replay_) {
            g_ = start_;
            pos_ = 0;
            eventsSeen_ = 0;
            playing_ = true;
            gameOverClosed_ = false;
        } else {
            app_.requestReplay();
        }
        return;
    }
    if (gfx.button(in, x + w - 230, by, 200, 40, "Look at the board")) gameOverClosed_ = true;
}

void GameScreen::passScreen() {
    Renderer& gfx = app_.gfx;
    const Input& in = app_.in;
    gfx.fillRect(0, 0, kScreenW, kScreenH, Color{12, 10, 16, 250});
    std::string who = g_.players[passTo_].name;
    gfx.textCentered("Pass to " + who, 640, 290, playerColor(passTo_), Font::Big);
    gfx.textCentered("Other players, look away. Click when " + who + " is ready.", 640, 340, kWhite);
    if (in.click || in.key == SDLK_SPACE || in.enter) {
        passing_ = false;
        shownViewer_ = passTo_;
        discard_ = Hand{};
    }
}

} // namespace pio
