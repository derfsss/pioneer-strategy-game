#include "ui/app.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <sstream>

#include "core/ai.hpp"
#include "core/save.hpp"
#include "ui/gamescreen.hpp"

#include "version.h" // generated at build time

namespace pio {

namespace {
const Color kGold{240, 200, 110};
const Color kWhite{255, 250, 240};
const Color kPanel{34, 30, 40, 225};
const Color kPanelEdge{200, 170, 110};

bool writeText(const std::string& path, const std::string& s) {
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "wb");
    if (!io) return false;
    bool ok = SDL_WriteIO(io, s.data(), s.size()) == s.size();
    return SDL_CloseIO(io) && ok;
}

std::string readText(const std::string& path) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) return {};
    std::string s(static_cast<const char*>(data), size);
    SDL_free(data);
    return s;
}
} // namespace

std::string randomName(const Settings& s, int seat) {
    static const char* pool[] = {"Emma",  "Oliver", "Grace", "Thomas", "Sophie", "James",  "Hannah", "Daniel",
                                 "Lucy",  "Henry",  "Chloe", "Samuel", "Ellie",  "Jack",   "Amelia", "Noah",
                                 "Isla",  "Leo",    "Ruby",  "Oscar",  "Mia",    "George", "Freya",  "Arthur",
                                 "Alice", "Harry",  "Erin",  "Adam",   "Nora",   "Peter",  "Laura",  "Martin"};
    constexpr int n = static_cast<int>(sizeof(pool) / sizeof(pool[0]));
    int start = static_cast<int>(SDL_GetTicks() / 7 + static_cast<Uint64>(seat) * 11) % n;
    for (int k = 0; k < n; ++k) {
        const char* cand = pool[(start + k) % n];
        bool used = false;
        for (int i = 0; i < 4; ++i)
            if (i != seat && s.names[i] == cand) used = true;
        if (!used && s.names[seat] != cand) return cand;
    }
    return pool[start];
}

Color playerColor(int p) {
    static const Color c[] = {{214, 52, 40}, {48, 104, 214}, {150, 84, 196}, {236, 236, 228}, {60, 170, 90}, {238, 146, 30}};
    return (p >= 0 && p < 6) ? c[p] : Color{128, 128, 128};
}

const char* rulesSummary() {
    return "GOAL: be the first to reach the points needed to win (10, unless you change it on the menu) on your own turn. Each settlement is worth 1 point, each city 2. "
           "Holding the Longest Trail (the longest unbroken road of 5 or more) or the Largest Patrol (3 or more "
           "Rangers played, more than anyone else) is worth 2 points each. Landmark cards are worth 1 point each "
           "and stay hidden until the end.\n"
           "\n"
           "FIRST PLAYER: everyone rolls both dice; the highest roll goes first (ties roll again).\n"
           "\n"
           "START: in turn order everyone places a settlement and a road next to it, then in reverse order a second "
           "pair. The second settlement collects one card from each land hex around it. (With Beginner start ticked on "
           "the menu, these pieces are already placed on a preset map.) Settlements must never be "
           "next to another building: always leave at least one empty corner between them.\n"
           "\n"
           "YOUR TURN: roll the dice. Every hex showing that number produces: each settlement on its corners earns "
           "1 card of its resource, each city 2. A hex with the bandit produces nothing. If the bank runs short of "
           "a resource for several players, nobody gets it.\n"
           "Then trade and build in any order, and end your turn.\n"
           "\n"
           "ROLLING 7: nothing is produced. Anyone holding more cards than the limit set on the menu (7 unless you change it) discards half (rounded down). You then "
           "move the bandit to a different hex and take a random card from one player with a building there.\n"
           "\n"
           "TRADING: on your turn, offer cards to the other players. They may accept, decline or make a counter-offer. "
           "On someone else's turn you may propose a trade to them (others may only trade with the player whose turn "
           "it is). You can't give cards away or swap like for like. Or trade 4 of a kind to the bank for any 1. A building on a "
           "harbour improves that: 3:1 for any resource, or 2:1 for the resource shown.\n"
           "\n"
           "BUILDING: Road = Brick + Lumber, joined to your road or building. Settlement = Brick + Lumber + Wool + "
           "Grain, at the end of your road. City = 3 Ore + 2 Grain, replacing one of your settlements. "
           "Development card = Wool + Grain + Ore. You have 15 roads, 5 settlements and 4 cities. You can't build "
           "a road through another player's building, and their buildings break your trail.\n"
           "\n"
           "DEVELOPMENT CARDS: play at most one per turn (before or after rolling), never on the turn you bought "
           "it. Ranger: move the bandit and rob. Trailblazers: two free roads. Good Harvest: any two cards from the "
           "bank. Market Corner: name a resource, everyone gives you all of theirs. Landmark: 1 hidden point.\n"
           "\n"
           "COMPUTER PLAYERS: the level sets how well they play. Beginners pick poor places, spend on whatever "
           "they can afford and discard carelessly; Experts plan their starting places for cities and keep "
           "building towards new places while they save. On their own turn Experts also think ahead: they try "
           "each move they could make over many imagined rounds (never peeking at your cards) and pick the one "
           "that works out best, so their turns take longer. With Play styles ticked on the menu, each computer "
           "player also has a hidden style for the game, each with its own plan from the first placement: an "
           "expander or road builder heads for brick, lumber and the Longest Trail, a city builder for ore "
           "and grain, an aggressive player for development cards and the bandit; others are cautious, "
           "trade a lot or spoil the leader's plans. No two at a table share a style.\n"
           "\n"
           "KEYS: Space rolls, Enter ends the turn, Esc opens the menu, right-click cancels building, L switches the log between All and "
           "Mine (only lines about you), F11 toggles full screen.";
}

App::App() = default;
App::~App() {
    if (game_ && !game_->isReplay()) recordLastGame(game_->game());
}

void App::recordLastGame(const Game& g) {
    if (debugRun || g.history.empty()) return;
    save("lastgame.txt", g);
}

void App::startReplay() {
    Game full;
    std::string err;
    if (!load("lastgame.txt", full, &err)) {
        menuMessage_ = "Could not load the last game: " + err;
        return;
    }
    std::vector<PlayerSetup> seats;
    for (const Player& p : full.players) seats.push_back({p.name, p.ai, p.aiLevel});
    Game start = newGame(seats, full.seed, full.rules);
    game_ = std::make_unique<GameScreen>(*this, std::move(start), full.history);
    editingName_ = -1;
    SDL_StopTextInput(window_);
}

// The game was called "Pioneer" until December 2026; its settings and saves
// were in Pioneer/Pioneer/ beside today's folder (%APPDATA% on Windows,
// ~/.local/share on Linux, ENVARC: on AmigaOS). On the first run under the new
// name they are copied across. The old folder is left as it was.
void App::copyOldPrefs() {
    static const char* const files[] = {"settings.txt", "autosave.txt", "save.txt", "lastgame.txt"};
    for (const char* f : files)
        if (SDL_GetPathInfo((prefDir_ + f).c_str(), nullptr)) return; // already in use
    std::string base = prefDir_;
    while (!base.empty() && (base.back() == '/' || base.back() == '\\')) base.pop_back();
    const size_t cut = base.find_last_of("/\\:");
    if (cut == std::string::npos) return;
    const char sep = prefDir_.back() == '\\' ? '\\' : '/';
    const std::string old = base.substr(0, cut + 1) + "Pioneer" + sep + "Pioneer" + sep;
    for (const char* f : files) {
        SDL_PathInfo info;
        if (SDL_GetPathInfo((old + f).c_str(), &info) && info.type == SDL_PATHTYPE_FILE)
            writeText(prefDir_ + f, readText(old + f));
    }
}

bool App::init(SDL_Window* w, SDL_Renderer* r) {
    window_ = w;
    const char* base = SDL_GetBasePath();
    std::string root = base ? std::string(base) + "assets/" : std::string("assets/");
    if (!prefOverride.empty()) {
        prefDir_ = prefOverride;
        if (prefDir_.back() != '/' && prefDir_.back() != '\\') prefDir_ += '/';
        SDL_CreateDirectory(prefDir_.c_str());
    } else if (char* pref = SDL_GetPrefPath("", "Pioneer Strategy Game")) {
        prefDir_ = pref;
        SDL_free(pref);
        copyOldPrefs();
    }
    loadSettings();
    // The window icon (title bar, task bar), drawn by tools/art/make_icon.py.
    if (std::string icon = readText(root + "icon.qoi"); !icon.empty()) {
        int iw = 0, ih = 0;
        std::vector<std::uint8_t> rgba;
        if (qoiDecode(reinterpret_cast<const std::uint8_t*>(icon.data()), icon.size(), iw, ih, rgba))
            if (SDL_Surface* s = SDL_CreateSurfaceFrom(iw, ih, SDL_PIXELFORMAT_RGBA32, rgba.data(), iw * 4)) {
                SDL_SetWindowIcon(w, s); // SDL copies it
                SDL_DestroySurface(s);
            }
    }
    // Button labels may come within 2 pixels of the edge before they shrink
    // (the small +/- buttons hold a full-size sign).
    gfx.theme.buttonPadding = 4;
    bool ok = gfx.init(r, root);
    if (!settings.renderer.empty() && settings.renderer != SDL_GetRendererName(r)) useRenderer(settings.renderer);
    audio.init(root);
    audio.setVolumes(settings.musicVolume, settings.effectsVolume);
    applyDisplay();
    return ok;
}

std::vector<Resolution> App::resolutions(bool windowed) const {
    const SDL_DisplayID disp = SDL_GetDisplayForWindow(window_);
    const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(disp);
    // A window must leave room for its border and title bar and the screen's own bars.
    auto fits = [&](Resolution r) { return !desk || (r.first <= desk->w - 16 && r.second <= desk->h - 40); };
    std::vector<Resolution> out;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(disp, &count);
    for (int i = 0; modes && i < count; ++i) {
        Resolution r{modes[i]->w, modes[i]->h};
        if ((!windowed || fits(r)) && std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    }
    SDL_free(modes);
    // The usual 16:9 sizes: when there is no mode list, and always for a
    // window (any size will do), plus the largest 16:9 window that fits. The
    // game is 16:9, so on a 1024x768 screen a 1000x562 window shows it at 78%
    // where 800x600, the largest display mode that fits, shrinks everything
    // (text too) to 62%.
    std::vector<Resolution> wide = {{1920, 1080}, {1600, 900}, {1280, 720}, {1024, 576}};
    if (windowed && desk) {
        int fw = std::min(desk->w - 24, (desk->h - 70) * 16 / 9) & ~7;
        if (fw >= 640 && fw < 1280) wide.push_back({fw, fw * 9 / 16});
    }
    if (out.empty() || windowed)
        for (Resolution r : wide)
            if ((!windowed || fits(r)) && std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    if (out.empty()) out.push_back({1024, 576});
    std::sort(out.begin(), out.end(), [](Resolution a, Resolution b) { return a > b; });
    return out;
}

Resolution App::effectiveResolution(const Settings& s) const {
    const bool windowed = !s.fullscreen;
    std::vector<Resolution> list = resolutions(windowed);
    Resolution want{s.resW, s.resH};
    if (s.resW > 0 && std::find(list.begin(), list.end(), want) != list.end()) return want;
    if (!windowed) {
        if (const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_)))
            return {desk->w, desk->h};
        return list.front();
    }
    // A window: 1280x720 if it fits, else the largest that does.
    if (std::find(list.begin(), list.end(), Resolution{1280, 720}) != list.end()) return {1280, 720};
    for (Resolution r : list)
        if (r.first <= 1280) return r;
    return list.back();
}

void App::applyDisplay() {
    SDL_SetRenderVSync(gfx.sdl(), settings.vsync ? 1 : 0);
    if (settings.fullscreen) {
        // The chosen resolution (or the desktop's) at the highest refresh rate it offers.
        const SDL_DisplayID disp = SDL_GetDisplayForWindow(window_);
        const auto [w, h] = effectiveResolution(settings);
        const SDL_DisplayMode* chosen = nullptr;
        int count = 0;
        SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(disp, &count);
        for (int i = 0; modes && i < count; ++i)
            if (modes[i]->w == w && modes[i]->h == h && (!chosen || modes[i]->refresh_rate > chosen->refresh_rate))
                chosen = modes[i];
        SDL_SetWindowFullscreenMode(window_, chosen); // nullptr = desktop mode
        SDL_SetWindowFullscreen(window_, true);
        SDL_free(modes);
    } else {
        SDL_SetWindowFullscreen(window_, false);
        // Only sizes that fit on the screen are offered (e.g. on a 1024x768 Workbench).
        const auto [w, h] = effectiveResolution(settings);
        SDL_SetWindowSize(window_, w, h);
        SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

// Replaces the SDL renderer (all textures are loaded again). If the chosen
// driver won't start, SDL's own choice is used and the page says so.
void App::useRenderer(const std::string& name) {
    SDL_DestroyRenderer(gfx.sdl());
    rendererNote_.clear();
    SDL_Renderer* r = SDL_CreateRenderer(window_, name.empty() ? nullptr : name.c_str());
    if (!r) {
        rendererNote_ = "Could not start " + name + "; using the automatic choice.";
        r = SDL_CreateRenderer(window_, nullptr);
    }
    SDL_SetRenderLogicalPresentation(r, kScreenW, kScreenH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    gfx.reset(r);
    applyDisplay(); // vsync and the window or screen mode
}

void App::loadSettings() {
    std::istringstream in(readText(prefDir_ + "settings.txt"));
    std::string key;
    while (in >> key) {
        if (key == "players") in >> settings.numPlayers;
        else if (key == "vp") in >> settings.vpToWin;
        else if (key == "handlimit") in >> settings.handLimit;
        else if (key == "preset") {
            int v = 0;
            in >> v;
            settings.presetMap = v != 0;
        } else if (key == "beginner") {
            int v = 0;
            in >> v;
            settings.beginnerStart = v != 0;
        } else if (key == "styles") {
            int v = 1;
            in >> v;
            settings.aiStyles = v != 0;
        }
        else if (key == "combined") {
            int v = 1;
            in >> v;
            settings.combinedTradeBuild = v != 0;
        } else if (key == "speed") in >> settings.aiSpeed;
        else if (key == "fullscreen") {
            int v = 0;
            in >> v;
            settings.fullscreen = v != 0;
        } else if (key == "res") in >> settings.resW >> settings.resH;
        else if (key == "vsync") {
            int v = 1;
            in >> v;
            settings.vsync = v != 0;
        } else if (key == "popups") {
            int v = 1;
            in >> v;
            settings.mapPopups = v != 0;
        } else if (key == "logmine") {
            int v = 0;
            in >> v;
            settings.logMine = v != 0;
        } else if (key == "rollhl") {
            in >> settings.rollHighlight;
            if (settings.rollHighlight < 0 || settings.rollHighlight > 2) settings.rollHighlight = 0;
        } else if (key == "aioffers") {
            in >> settings.aiOffers;
            if (settings.aiOffers < 0 || settings.aiOffers > 2) settings.aiOffers = 1;
        } else if (key == "autodecline") {
            int v = 1;
            in >> v;
            settings.autoDecline = v != 0;
        } else if (key == "renderer") {
            std::getline(in, settings.renderer);
            settings.renderer.erase(0, settings.renderer.find_first_not_of(' '));
            if (settings.renderer == "compositing") settings.renderer.clear();
        } else if (key == "music") in >> settings.musicVolume;
        else if (key == "effects") in >> settings.effectsVolume;
        else if (key == "seat") {
            int i = 0, ai = 0, level = 2;
            in >> i >> ai >> level;
            if (i >= 0 && i < 4) settings.aiLevel[i] = std::clamp(level, 0, kAiLevels - 1);
            std::string name;
            std::getline(in, name);
            if (!name.empty() && name[0] == ' ') name.erase(0, 1);
            if (i >= 0 && i < 4) {
                settings.ai[i] = ai != 0;
                if (!name.empty()) settings.names[i] = name.substr(0, 14);
            }
        }
    }
    settings.numPlayers = std::clamp(settings.numPlayers, 3, 4);
    settings.vpToWin = std::clamp(settings.vpToWin, 5, 15);
    settings.handLimit = std::clamp(settings.handLimit, 5, 15);
    if (settings.beginnerStart) settings.presetMap = true;
    savedSettings_ = readText(prefDir_ + "settings.txt");
    settings.aiSpeed = std::clamp(settings.aiSpeed, 0, 3);
    settings.musicVolume = std::clamp(settings.musicVolume, 0, 10);
    settings.effectsVolume = std::clamp(settings.effectsVolume, 0, 10);
}

void App::saveSettings() {
    savedSettings_ = settingsText();
    writeText(prefDir_ + "settings.txt", savedSettings_);
}

std::string App::settingsText() const {
    std::ostringstream o;
    o << "players " << settings.numPlayers << "\nvp " << settings.vpToWin << "\nhandlimit " << settings.handLimit
      << "\npreset " << (settings.presetMap ? 1 : 0) << "\nbeginner " << (settings.beginnerStart ? 1 : 0)
      << "\nstyles " << (settings.aiStyles ? 1 : 0) << "\ncombined "
      << (settings.combinedTradeBuild ? 1 : 0) << "\nspeed " << settings.aiSpeed << "\nfullscreen "
      << (settings.fullscreen ? 1 : 0) << "\nres " << settings.resW << ' ' << settings.resH
      << "\nvsync " << (settings.vsync ? 1 : 0) << "\npopups " << (settings.mapPopups ? 1 : 0)
      << "\nlogmine " << (settings.logMine ? 1 : 0)
      << "\nrollhl " << settings.rollHighlight << "\nautodecline " << (settings.autoDecline ? 1 : 0) << "\naioffers " << settings.aiOffers << "\nmusic "
      << settings.musicVolume << "\neffects " << settings.effectsVolume << '\n';
    if (!settings.renderer.empty()) o << "renderer " << settings.renderer << '\n';
    for (int i = 0; i < 4; ++i)
        o << "seat " << i << ' ' << (settings.ai[i] ? 1 : 0) << ' ' << settings.aiLevel[i] << ' ' << settings.names[i]
          << '\n';
    return o.str();
}

bool App::save(const std::string& file, const Game& g) { return writeText(prefDir_ + file, saveGame(g)); }

bool App::load(const std::string& file, Game& g, std::string* err) {
    std::string s = readText(prefDir_ + file);
    if (s.empty()) {
        if (err) *err = "no saved game";
        return false;
    }
    return loadGame(s, g, err);
}

bool App::saveExists(const std::string& file) const {
    SDL_PathInfo info;
    return SDL_GetPathInfo((prefDir_ + file).c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

void App::startNewGame() {
    saveSettings();
    std::vector<PlayerSetup> seats;
    for (int i = 0; i < settings.numPlayers; ++i)
        seats.push_back({settings.names[i], settings.ai[i], settings.aiLevel[i]});
    RuleSet rules;
    rules.vpToWin = settings.vpToWin;
    rules.handLimit = settings.handLimit;
    rules.boardSetup = settings.presetMap || settings.beginnerStart ? 2 : 1;
    rules.beginnerStart = settings.beginnerStart;
    rules.combinedTradeBuild = settings.combinedTradeBuild;
    rules.aiStyles = settings.aiStyles;
    std::uint64_t seed = (static_cast<std::uint64_t>(std::time(nullptr)) << 20) ^ SDL_GetPerformanceCounter();
    startGame(newGame(seats, seed, rules));
}

void App::debugStart(bool allAi, std::uint64_t seed, int speed) {
    std::vector<PlayerSetup> seats;
    for (int i = 0; i < settings.numPlayers; ++i)
        seats.push_back({settings.names[i], allAi || (debugHumans >= 0 ? i >= debugHumans : settings.ai[i]),
                         settings.aiLevel[i]});
    settings.aiSpeed = speed;
    debugRun = true;
    RuleSet rules;
    rules.aiStyles = settings.aiStyles;
    startGame(newGame(seats, seed, rules));
}

void App::startGame(Game g) {
    game_ = std::make_unique<GameScreen>(*this, std::move(g));
    editingName_ = -1;
    SDL_StopTextInput(window_);
}

void App::toMenu() {
    // Called from inside the game screen's frame; destroy it afterwards.
    pendingMenu_ = true;
}

namespace {
// The fields the settings page edits.
void copyPage(Settings& to, const Settings& from) {
    to.aiSpeed = from.aiSpeed;
    to.fullscreen = from.fullscreen;
    to.resW = from.resW;
    to.resH = from.resH;
    to.vsync = from.vsync;
    to.mapPopups = from.mapPopups;
    to.autoDecline = from.autoDecline;
    to.aiOffers = from.aiOffers;
    to.rollHighlight = from.rollHighlight;
    to.renderer = from.renderer;
    to.musicVolume = from.musicVolume;
    to.effectsVolume = from.effectsVolume;
}
bool samePage(const Settings& a, const Settings& b) {
    return a.aiSpeed == b.aiSpeed && a.fullscreen == b.fullscreen && a.resW == b.resW &&
           a.resH == b.resH && a.vsync == b.vsync && a.mapPopups == b.mapPopups &&
           a.autoDecline == b.autoDecline && a.aiOffers == b.aiOffers && a.rollHighlight == b.rollHighlight && a.renderer == b.renderer && a.musicVolume == b.musicVolume &&
           a.effectsVolume == b.effectsVolume;
}
} // namespace

void App::openSettings() {
    edit_ = settings;
    showSettings_ = true;
}

void App::toggleFullscreen() {
    settings.fullscreen = !settings.fullscreen;
    edit_.fullscreen = settings.fullscreen;
    applyDisplay();
    saveSettings();
}

void App::handleEvent(const SDL_Event& e) {
    in.handle(e);
    if (e.type == SDL_EVENT_QUIT) quit_ = true;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) toggleFullscreen();
}

bool App::loadScript(const std::string& path) {
    std::istringstream in(readText(path));
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back(); // a script saved with CRLF endings
        if (!line.empty() && line[0] != '#') script_.push_back(line);
    }
    return !script_.empty();
}

// One command per line: wait S | click X Y | rclick X Y | key space|enter|escape
// | auto [N] | clickv V | clicke E | clickh H | shot FILE.bmp | quit
void App::runScript(double dt) {
    if (scriptWait_ > 0) {
        scriptWait_ -= dt;
        return;
    }
    while (scriptPos_ < script_.size()) {
        std::istringstream ls(script_[scriptPos_++]);
        std::string cmd;
        ls >> cmd;
        if (cmd == "wait") {
            ls >> scriptWait_;
            return;
        } else if (cmd == "discardtest" && game_) {
            game_->debugDiscard();
            return;
        } else if (cmd == "citytest" && game_) { // citytest 0|1: city cards; 1 also makes every settlement a city
            int all = 0;
            ls >> all;
            game_->debugCityTest(all != 0);
            return;
        } else if (cmd == "roadtest" && game_) { // no cards, then play Road Building
            game_->debugRoadTest();
            return;
        } else if (cmd == "report" && game_) { // report FILE LABEL: append the build state to FILE
            std::string file, label;
            ls >> file;
            std::getline(ls, label);
            if (FILE* f = std::fopen(file.c_str(), "a")) {
                std::fprintf(f, "%s:%s\n", label.empty() ? "" : label.c_str() + 1, game_->debugReport().c_str());
                std::fclose(f);
            }
            continue;
        } else if (cmd == "wheel") { // wheel X Y N: the mouse wheel, N notches (up is positive)
            ls >> in.mx >> in.my >> in.wheel;
            return;
        } else if (cmd == "click" || cmd == "rclick") {
            ls >> in.mx >> in.my;
            (cmd == "click" ? in.click : in.rclick) = true;
            return;
        } else if ((cmd == "clickv" || cmd == "clicke" || cmd == "clickh") && game_) {
            int i = 0;
            ls >> i;
            SDL_FPoint p = cmd == "clickv" ? game_->vertexPos(i) : cmd == "clicke" ? game_->edgePos(i) : game_->hexPos(i);
            in.mx = p.x;
            in.my = p.y;
            in.click = true;
            return;
        } else if (cmd == "waitturn" && game_) {
            // Hold here (answering anything else the AI's way) until a human starts a turn.
            int st = game_->debugHumanState();
            if (st == 1 || st == 3) continue;
            if (st == 2) game_->debugAuto();
            if (st == 4) in.click = true; // clear a pass screen
            --scriptPos_;
            return;
        } else if (cmd == "waitask" && game_) {
            // Hold here (playing the humans' moves the AI's way) until a computer
            // player's trade offer is waiting for a human's answer.
            const Game& g = game_->game();
            bool asked = false;
            if (g.offer.active && g.players[static_cast<size_t>(g.offer.from)].ai)
                for (size_t p = 0; p < g.players.size(); ++p)
                    if (!g.players[p].ai && (g.offer.targets & (1u << p)) && g.offer.reply[p] == 0) asked = true;
            if (asked) continue;
            int st = game_->debugHumanState();
            if (st == 3) continue;
            if (st == 1 || st == 2) game_->debugAuto();
            if (st == 4) in.click = true;
            --scriptPos_;
            return;
        } else if (cmd == "clickai" && game_) {
            SDL_FPoint p;
            if (game_->debugAiTarget(p)) {
                in.mx = p.x;
                in.my = p.y;
                in.click = true;
            }
            return;
        } else if (cmd == "key") {
            std::string k;
            ls >> k;
            if (k == "space") in.key = SDLK_SPACE;
            if (k == "left") in.key = SDLK_LEFT;
            if (k == "right") in.key = SDLK_RIGHT;
            if (k == "enter") in.key = SDLK_RETURN, in.enter = true;
            if (k == "escape") in.key = SDLK_ESCAPE, in.escape = true;
            if (k.size() == 1 && k[0] >= 'a' && k[0] <= 'z') in.key = SDLK_A + (k[0] - 'a'); // a letter key
            return;
        } else if (cmd == "auto" && game_) {
            int n = 1;
            ls >> n;
            for (int i = 0; i < n; ++i) game_->debugAuto();
            return;
        } else if (cmd == "shot") {
            ls >> scriptShot_;
            return;
        } else if (cmd == "type") {
            std::string rest;
            std::getline(ls, rest);
            if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            in.typed += rest;
            return;
        } else if (cmd == "backspace") {
            in.backspace = true;
            return;
        } else if (cmd == "pass") {
            // Click through a pass-the-device screen if one is up.
            in.click = true;
            return;
        } else if (cmd == "speed") {
            ls >> settings.aiSpeed;
            continue;
        } else if (cmd == "quit") {
            quit_ = true;
            return;
        }
    }
}

void App::frame(double dt) {
    SDL_Renderer* r = gfx.sdl();
    if (!script_.empty()) runScript(dt);
    SDL_SetRenderDrawColor(r, 10, 30, 50, 255);
    SDL_RenderClear(r);
    audio.update();
    // While the settings page is up, the screen under it gets no input.
    Input real = in;
    const bool settingsWasOpen = showSettings_;
    if (showSettings_) {
        in.click = in.rclick = in.enter = in.escape = in.backspace = false;
        in.key = 0;
        in.typed.clear();
        in.mx = in.my = -1000;
    }
    if (game_) game_->frame(dt);
    else drawMenu();
    if (showSettings_) {
        in = real;
        // The click that opened the page must not also press something on it.
        if (!settingsWasOpen) in.click = in.rclick = false;
        drawSettings();
    }
    if (gfx.takeClicked()) audio.play(Sfx::Click);
    if (pendingMenu_) {
        pendingMenu_ = false;
        if (game_ && !game_->isReplay()) recordLastGame(game_->game());
        game_.reset();
        menuMessage_.clear();
    }
    if (pendingReplay_) {
        pendingReplay_ = false;
        if (game_ && !game_->isReplay()) recordLastGame(game_->game());
        game_.reset();
        startReplay();
    }
    clock_ += dt;
    if (!scriptShot_.empty()) {
        if (SDL_Surface* shot = SDL_RenderReadPixels(r, nullptr)) {
            SDL_SaveBMP(shot, scriptShot_.c_str());
            SDL_DestroySurface(shot);
        }
        scriptShot_.clear();
    }
    if (shotAt >= 0 && clock_ >= shotAt) {
        if (SDL_Surface* shot = SDL_RenderReadPixels(r, nullptr)) {
            SDL_SaveBMP(shot, shotPath.c_str());
            SDL_DestroySurface(shot);
        }
        quit_ = true;
    }
    SDL_RenderPresent(r);
    if (pendingRenderer_) {
        pendingRenderer_ = false;
        useRenderer(settings.renderer);
    }
    in.click = in.rclick = in.backspace = in.enter = in.escape = false;
    in.key = 0;
    in.wheel = 0;
    in.typed.clear();
}

bool rulesPanel(Renderer& gfx, const Input& in, float& scroll) {
    const float w = 900, h = 640, x = 640 - w / 2, y = 40;
    gfx.panel(x, y, w, h, Color{30, 26, 36, 250}, kPanelEdge);
    gfx.textCentered("How to play", x + w / 2, y + 10, kGold, Font::Big);
    // The text scrolls in the space between the title and the Close button.
    const float top = y + 56, viewH = h - 56 - 64, textW = w - 64;
    const float textH = gfx.textWrapped(rulesSummary(), 0, 0, textW, kWhite, Font::Small, false);
    const float maxScroll = std::max(0.0f, textH - viewH);
    if (in.in(x, y, w, h)) scroll -= in.wheel * 60.0f;
    switch (in.key) {
    case SDLK_DOWN: scroll += 40; break;
    case SDLK_UP: scroll -= 40; break;
    case SDLK_PAGEDOWN: case SDLK_SPACE: scroll += viewH - 40; break;
    case SDLK_PAGEUP: scroll -= viewH - 40; break;
    case SDLK_HOME: scroll = 0; break;
    case SDLK_END: scroll = maxScroll; break;
    default: break;
    }
    scroll = std::clamp(scroll, 0.0f, maxScroll);
    const SDL_Rect clip{static_cast<int>(x + 4), static_cast<int>(top), static_cast<int>(w - 8), static_cast<int>(viewH)};
    SDL_SetRenderClipRect(gfx.sdl(), &clip);
    gfx.textWrapped(rulesSummary(), x + 24, top - scroll, textW, kWhite, Font::Small);
    SDL_SetRenderClipRect(gfx.sdl(), nullptr);
    if (maxScroll > 0) {
        // A scroll bar, and a hint while there is more below.
        const float bx = x + w - 22, thumbH = std::max(40.0f, viewH * viewH / textH);
        gfx.fillRect(bx, top, 8, viewH, Color{255, 255, 255, 30});
        gfx.fillRect(bx, top + (viewH - thumbH) * (scroll / maxScroll), 8, thumbH, kGold);
        if (scroll < maxScroll)
            gfx.text("Scroll for more (mouse wheel or arrow keys)", x + 24, y + h - 44, Color{200, 190, 170}, Font::Small);
    }
    return !(gfx.button(in, x + w - 140, y + h - 50, 120, 36, "Close") || in.escape);
}

void App::drawMenu() {
    gfx.image("title_bg", 0, 0, kScreenW, kScreenH);
    // Title and the two panels (new game; saved games and the rest) are centred
    // as one block.
    const float cxs = kScreenW / 2.0f;
    // "Pioneer Strategy Game": PIONEER large, STRATEGY GAME under it.
    gfx.textCentered("PIONEER", cxs + 3, 22 + 3, Color{0, 0, 0, 140}, Font::Big);
    gfx.textCentered("PIONEER", cxs, 22, kGold, Font::Big);
    gfx.textCentered("STRATEGY GAME", cxs + 2, 64 + 2, Color{0, 0, 0, 140}, Font::Normal);
    gfx.textCentered("STRATEGY GAME", cxs, 64, kGold, Font::Normal);
    gfx.textCentered("Settle the island. Trade, build, and grow.", cxs, 96, kWhite, Font::Small);

    if (showRules_) {
        showRules_ = rulesPanel(gfx, in, rulesScroll_);
        return;
    }

    const float sideW = 260, gap = 20;
    float w = 580, h = 530, x = (kScreenW - (w + gap + sideW)) / 2, y = 124;
    gfx.panel(x, y, w, h, kPanel, kPanelEdge);
    gfx.text("New game", x + 20, y + 14, kGold, Font::Normal);

    gfx.text("Players:", x + 20, y + 54, kWhite, Font::Small);
    for (int n = 3; n <= 4; ++n)
        if (gfx.button(in, x + 110 + (n - 3) * 60, y + 48, 52, 28, std::to_string(n), true, settings.numPlayers == n,
                       Font::Small))
            settings.numPlayers = n;

    for (int i = 0; i < 4; ++i) {
        float sy = y + 92 + i * 46;
        bool on = i < settings.numPlayers;
        gfx.fillRect(x + 20, sy, 10, 34, on ? playerColor(i) : Color{60, 60, 60});
        bool editing = editingName_ == i;
        // Click a name to type a new one.
        if (gfx.button(in, x + 40, sy, 176, 34, settings.names[i] + (editing && static_cast<int>(SDL_GetTicks() / 500) % 2 ? "_" : ""),
                       on, editing, Font::Small)) {
            editingName_ = i;
            SDL_StartTextInput(window_);
        }
        if (on && !editing && in.in(x + 40, sy, 176, 34)) gfx.text("click to rename", x + 40, sy - 15, Color{220, 210, 190}, Font::Small);
        if (gfx.button(in, x + 222, sy, 76, 34, "Human", on, !settings.ai[i], Font::Small)) settings.ai[i] = false;
        if (gfx.button(in, x + 302, sy, 90, 34, "Computer", on, settings.ai[i], Font::Small)) {
            if (!settings.ai[i] && (settings.names[i] == "Player" || settings.names[i].rfind("Player ", 0) == 0))
                settings.names[i] = randomName(settings, i);
            settings.ai[i] = true;
        }
        if (settings.ai[i]) {
            // Skill: left-click for harder, right-click for easier.
            int& lv = settings.aiLevel[i];
            if (gfx.button(in, x + 398, sy, 110, 34, aiLevelName(lv), on, false, Font::Small)) lv = (lv + 1) % kAiLevels;
            if (on && in.rclick && in.in(x + 398, sy, 110, 34)) lv = (lv + kAiLevels - 1) % kAiLevels;
            if (gfx.button(in, x + 514, sy, 46, 34, "new", on, false, Font::Small)) settings.names[i] = randomName(settings, i);
        }
    }
    // Experts think ahead on their own turns, which takes a while: say so when one is picked.
    bool expert = false;
    for (int i = 0; i < settings.numPlayers; ++i) expert = expert || (settings.ai[i] && settings.aiLevel[i] == kAiLevels - 1);
    if (expert)
        gfx.text("Experts think ahead: their turns take longer.", x + 40, y + 276,
                 Color{255, 190, 90}, Font::Small);
    else
        gfx.text("Skill: click for harder, right-click for easier. \"new\" picks another name.", x + 40, y + 276,
                 Color{200, 190, 170}, Font::Small);
    if (editingName_ >= 0) {
        std::string& nm = settings.names[editingName_];
        for (char c : in.typed)
            if (c >= 32 && c < 127 && nm.size() < 14) nm += c;
        if (in.backspace && !nm.empty()) nm.pop_back();
        if (in.enter || in.escape || (in.click && !in.in(x + 40, y + 92 + editingName_ * 46, 176, 34))) {
            if (nm.empty()) nm = "Player " + std::to_string(editingName_ + 1);
            editingName_ = -1;
            SDL_StopTextInput(window_);
        }
    }

    float oy = y + 310;
    gfx.text("Points to win:", x + 20, oy + 6, kWhite, Font::Small);
    if (gfx.button(in, x + 150, oy, 30, 28, "-", settings.vpToWin > 5, false, Font::Small)) settings.vpToWin--;
    gfx.textCentered(std::to_string(settings.vpToWin), x + 205, oy + 3, kGold, Font::Normal);
    if (gfx.button(in, x + 230, oy, 30, 28, "+", settings.vpToWin < 15, false, Font::Small)) settings.vpToWin++;

    gfx.text("Turn order:", x + 20, oy + 46, kWhite, Font::Small);
    if (gfx.button(in, x + 150, oy + 40, 180, 28, "Trade & build freely", true, settings.combinedTradeBuild, Font::Small))
        settings.combinedTradeBuild = true;
    if (gfx.button(in, x + 336, oy + 40, 180, 28, "Trade, then build", true, !settings.combinedTradeBuild, Font::Small))
        settings.combinedTradeBuild = false;

    gfx.text("Rolling a 7:", x + 20, oy + 86, kWhite, Font::Small);
    if (gfx.button(in, x + 150, oy + 80, 30, 28, "-", settings.handLimit > 5, false, Font::Small)) settings.handLimit--;
    gfx.textCentered(std::to_string(settings.handLimit), x + 205, oy + 83, kGold, Font::Normal);
    if (gfx.button(in, x + 230, oy + 80, 30, 28, "+", settings.handLimit < 15, false, Font::Small)) settings.handLimit++;
    gfx.text("players holding " + std::to_string(settings.handLimit + 1) + "+ cards discard half", x + 270, oy + 86,
             Color{220, 210, 190}, Font::Small);

    if (tickBox(x + 20, oy + 122, "Preset map", settings.presetMap)) {
        settings.presetMap = !settings.presetMap;
        if (!settings.presetMap) settings.beginnerStart = false;
    }
    if (tickBox(x + 200, oy + 122, "Beginner start", settings.beginnerStart)) {
        settings.beginnerStart = !settings.beginnerStart;
        if (settings.beginnerStart) settings.presetMap = true;
    }
    if (tickBox(x + 380, oy + 122, "Play styles", settings.aiStyles)) settings.aiStyles = !settings.aiStyles;
    if (in.in(x + 20, oy + 118, 540, 30)) {
        const char* tip = in.mx < x + 200
                              ? "One of Pioneer's fixed, balanced maps. Unticked: a new random board every game, with the "
                                "number discs laid in a spiral."
                          : in.mx < x + 380
                              ? "Starting settlements and roads are already placed, so play starts with the first roll "
                                "(on a preset map)."
                              : "Each computer player secretly gets its own plan for the game: an expander, road "
                                "builder, city builder, aggressive, cautious, a trader, a spoiler or balanced. "
                                "Unticked: all computer players of a level play alike.";
        float tw = 380, th = gfx.textWrapped(tip, 0, 0, tw - 16, kWhite, Font::Small, false) + 12;
        gfx.panel(x + 20, oy + 114 - th, tw, th, Color{20, 18, 26, 245}, kPanelEdge);
        gfx.textWrapped(tip, x + 28, oy + 120 - th, tw - 16, kWhite, Font::Small);
    }

    if (gfx.button(in, x + 20, y + h - 58, 200, 44, "Start game")) startNewGame();
    // Back to the standard rules (the players and names stay as they are).
    if (gfx.button(in, x + w - 200, y + h - 52, 180, 36, "Reset defaults", true, false, Font::Small)) {
        const Settings d;
        settings.vpToWin = d.vpToWin;
        settings.combinedTradeBuild = d.combinedTradeBuild;
        settings.handLimit = d.handLimit;
        settings.presetMap = d.presetMap;
        settings.beginnerStart = d.beginnerStart;
        settings.aiStyles = d.aiStyles;
    }
    // New-game choices are kept for next time as soon as they change.
    if (editingName_ < 0 && settingsText() != savedSettings_) saveSettings();

    // Right-hand panel, as tall as the new-game one: saved games, then help
    // and settings, Quit at the foot.
    const float px = x + w + gap;
    gfx.panel(px, y, sideW, h, kPanel, kPanelEdge);
    const float rx = px + 20, ry = y + 44; // under the "Saved games" heading, level with "New game"
    bool hasAuto = saveExists("autosave.txt"), hasSave = saveExists("save.txt");
    auto tryLoad = [&](const char* file) {
        Game g;
        std::string err;
        if (load(file, g, &err)) startGame(std::move(g));
        else menuMessage_ = "Could not load: " + err;
    };
    gfx.text("Saved games", rx, y + 14, kGold, Font::Normal);
    if (gfx.button(in, rx, ry, 220, 44, "Continue", hasAuto)) tryLoad("autosave.txt");
    if (gfx.button(in, rx, ry + 54, 220, 44, "Load saved game", hasSave)) tryLoad("save.txt");
    if (gfx.button(in, rx, ry + 108, 220, 44, "Watch last game", saveExists("lastgame.txt"))) startReplay();
    gfx.text("Help and options", rx, ry + 182, kGold, Font::Normal);
    if (gfx.button(in, rx, ry + 212, 220, 44, "How to play")) {
        showRules_ = true;
        rulesScroll_ = 0;
    }
    if (gfx.button(in, rx, ry + 266, 220, 44, "Settings")) openSettings();
    if (!menuMessage_.empty()) gfx.textWrapped(menuMessage_, rx, ry + 326, 220, Color{255, 160, 130}, Font::Small);
    if (gfx.button(in, rx, y + h - 64, 220, 44, "Quit")) quit_ = true;

    gfx.textCentered("v" PIONEER_VERSION " beta  -  F11 full screen", cxs, y + h + 16, Color{220, 210, 190, 200}, Font::Small);
}

bool App::tickBox(float x, float y, const std::string& label, bool on, bool enabled) {
    const float box = 22;
    float lw = gfx.textWidth(label, Font::Small);
    bool hover = enabled && in.in(x, y, box + 10 + lw, box);
    Color edge = !enabled ? Color{90, 84, 78} : hover ? kGold : kPanelEdge;
    gfx.fillRect(x, y, box, box, Color{20, 18, 24});
    gfx.rect(x, y, box, box, edge);
    if (on) { // a tick
        Color c = enabled ? kGold : Color{120, 110, 100};
        gfx.line(x + 5, y + 11, x + 9, y + 16, 3, c);
        gfx.line(x + 9, y + 16, x + 17, y + 5, 3, c);
    }
    gfx.text(label, x + box + 10, y + 2, enabled ? kWhite : Color{140, 130, 120}, Font::Small);
    if (hover && in.click) {
        gfx.markClicked();
        return true;
    }
    return false;
}

void App::drawSettings() {
    // Changes are made to edit_; only Apply puts them into effect. Each tab has
    // its own Reset defaults, which sets that tab's choices back to the defaults.
    Settings& e = edit_;
    const Settings d;
    gfx.fillRect(0, 0, kScreenW, kScreenH, Color{0, 0, 0, 150});
    float w = 700, h = 560, x = 640 - w / 2, y = 80;
    gfx.panel(x, y, w, h, Color{30, 26, 36, 250}, kPanelEdge);
    gfx.textCentered("Settings", x + w / 2, y + 10, kGold, Font::Big);
    const Color label{230, 220, 200};
    const char* tabs[] = {"Display", "Sound", "Game"};
    for (int t = 0; t < 3; ++t)
        if (gfx.button(in, x + 30 + t * 150, y + 58, 140, 34, tabs[t], true, settingsTab_ == t, Font::Small)) settingsTab_ = t;
    gfx.line(x + 20, y + 100, x + w - 20, y + 100, 1, Color{120, 100, 80});
    float lx = x + 30, cx = x + 230, ry = y + 120, row = 56;

    if (settingsTab_ == 0) {
        gfx.text("Display", lx, ry + 7, label);
        if (gfx.button(in, cx, ry, 140, 34, "Window", true, !e.fullscreen, Font::Small)) e.fullscreen = false;
        if (gfx.button(in, cx + 150, ry, 140, 34, "Full screen", true, e.fullscreen, Font::Small)) e.fullscreen = true;
        ry += row;
        gfx.text("Resolution", lx, ry + 7, label);
        {
            // One list for both: a window offers only the sizes that fit on the desktop
            // (and runs at the desktop's refresh rate); full screen uses the highest
            // refresh rate the chosen size offers.
            const std::vector<Resolution> list = resolutions(!e.fullscreen);
            const Resolution now = effectiveResolution(e);
            const int n = static_cast<int>(list.size());
            int cur = static_cast<int>(std::find(list.begin(), list.end(), now) - list.begin());
            if (cur >= n) cur = -1;
            int next = cur;
            // The list runs largest first: "<" steps to a smaller size, ">" to a larger one (both wrap round).
            if (gfx.button(in, cx, ry, 40, 34, "<", n > 1, false, Font::Small)) next = cur < 0 ? n - 1 : (cur + 1) % n;
            gfx.panel(cx + 46, ry, 196, 34, Color{20, 18, 24}, Color{90, 80, 70});
            gfx.textCentered(std::to_string(now.first) + "x" + std::to_string(now.second), cx + 144, ry + 8, kWhite,
                             Font::Small);
            if (gfx.button(in, cx + 248, ry, 40, 34, ">", n > 1, false, Font::Small)) next = cur <= 0 ? (cur < 0 ? 0 : n - 1) : cur - 1;
            if (next != cur && next >= 0) e.resW = list[next].first, e.resH = list[next].second;
        }
        ry += row;
        gfx.text("Renderer", lx, ry + 7, label);
        {
            // Only the render drivers this build of SDL has; "Automatic" lets SDL pick.
            std::vector<std::string> list{""};
            for (int i = 0; i < SDL_GetNumRenderDrivers(); ++i)
                if (const char* d = SDL_GetRenderDriver(i))
                    if (std::string(d) != "compositing") list.push_back(d); // can't draw filled shapes
            const int n = static_cast<int>(list.size());
            int cur = static_cast<int>(std::find(list.begin(), list.end(), e.renderer) - list.begin());
            if (cur >= n) cur = 0;
            if (gfx.button(in, cx, ry, 40, 34, "<", n > 1, false, Font::Small)) e.renderer = list[(cur + n - 1) % n];
            gfx.panel(cx + 46, ry, 196, 34, Color{20, 18, 24}, Color{90, 80, 70});
            gfx.textCentered(e.renderer.empty() ? std::string("Automatic") : e.renderer, cx + 144, ry + 8, kWhite,
                             Font::Small);
            if (gfx.button(in, cx + 248, ry, 40, 34, ">", n > 1, false, Font::Small)) e.renderer = list[(cur + 1) % n];
            gfx.text(std::string("in use: ") + SDL_GetRendererName(gfx.sdl()), cx + 300, ry + 8,
                     Color{190, 180, 160}, Font::Small);
            if (!rendererNote_.empty()) gfx.text(rendererNote_, cx, ry + 38, Color{255, 170, 130}, Font::Small);
        }
        ry += row + (rendererNote_.empty() ? 0 : 14);
        gfx.text("Vertical sync", lx, ry + 7, label);
        if (gfx.button(in, cx, ry, 140, 34, "On", true, e.vsync, Font::Small)) e.vsync = true;
        if (gfx.button(in, cx + 150, ry, 140, 34, "Off", true, !e.vsync, Font::Small)) e.vsync = false;
    } else if (settingsTab_ == 1) {
        auto slider = [&](const char* name, int& v, float yy) {
            gfx.text(name, lx, yy + 7, label);
            if (gfx.button(in, cx, yy, 34, 34, "-", v > 0, false, Font::Small)) --v;
            for (int i = 0; i < 10; ++i) {
                float bx = cx + 42 + i * 22;
                Color c = i < v ? kGold : Color{70, 64, 60};
                gfx.fillRect(bx, yy + 6, 18, 22, c);
                if (in.click && in.in(bx, yy, 20, 34)) v = i + 1;
            }
            if (gfx.button(in, cx + 268, yy, 34, 34, "+", v < 10, false, Font::Small)) ++v;
            gfx.text(v == 0 ? "off" : std::to_string(v * 10) + "%", cx + 314, yy + 8, kWhite, Font::Small);
        };
        slider("Music volume", e.musicVolume, ry);
        ry += row;
        slider("Effects volume", e.effectsVolume, ry);
        if (!audio.available()) gfx.text("(no sound device)", cx + 370, ry - row + 8, Color{255, 160, 130}, Font::Small);
    } else {
        gfx.text("Computer speed", lx, ry + 7, label);
        const char* speeds[] = {"Slow", "Normal", "Fast", "Instant"};
        for (int s = 0; s < 4; ++s)
            if (gfx.button(in, cx + s * 108, ry, 102, 34, speeds[s], true, e.aiSpeed == s, Font::Small)) e.aiSpeed = s;
        ry += row;
        gfx.text("Map info popups", lx, ry + 7, label);
        if (gfx.button(in, cx, ry, 140, 34, "On", true, e.mapPopups, Font::Small)) e.mapPopups = true;
        if (gfx.button(in, cx + 150, ry, 140, 34, "Off", true, !e.mapPopups, Font::Small)) e.mapPopups = false;
        ry += row;
        gfx.text("Dice roll highlight", lx, ry + 7, label);
        const char* hls[] = {"Spotlight", "Outline", "Outline + gains"};
        for (int s = 0; s < 3; ++s)
            if (gfx.button(in, cx + s * 150, ry, 140, 34, hls[s], true, e.rollHighlight == s, Font::Small))
                e.rollHighlight = s;
        ry += row;
        gfx.text("Auto-decline trades", lx, ry + 7, label);
        if (gfx.button(in, cx, ry, 140, 34, "On", true, e.autoDecline, Font::Small)) e.autoDecline = true;
        if (gfx.button(in, cx + 150, ry, 140, 34, "Off", true, !e.autoDecline, Font::Small)) e.autoDecline = false;
        gfx.text("declines offers asking for cards you don't have", cx, ry + 38, Color{190, 180, 160}, Font::Small);
        ry += row + 14;
        gfx.text("Computer offers", lx, ry + 7, label);
        const char* offs[] = {"Off", "After your roll", "After a pause"};
        for (int s = 0; s < 3; ++s)
            if (gfx.button(in, cx + s * 150, ry, 140, 34, offs[s], true, e.aiOffers == s, Font::Small)) e.aiOffers = s;
        gfx.text("trades offered on your turn, in one window beside the board", cx, ry + 38,
                 Color{190, 180, 160}, Font::Small);
        ry += row + 14;
        gfx.textWrapped("The rules for a new game (points to win, the 7, the map) are on the New game page.", lx, ry + 10,
                        w - 60, Color{190, 180, 160}, Font::Small);
    }

    // This tab only, back to the defaults (still needs Apply).
    float by = y + h - 54;
    if (gfx.button(in, x + 20, by, 150, 38, "Reset defaults")) {
        if (settingsTab_ == 0) {
            e.fullscreen = d.fullscreen;
            e.resW = d.resW;
            e.resH = d.resH;
            e.vsync = d.vsync;
            e.renderer = d.renderer;
        } else if (settingsTab_ == 1) {
            e.musicVolume = d.musicVolume;
            e.effectsVolume = d.effectsVolume;
        } else {
            e.aiSpeed = d.aiSpeed;
            e.mapPopups = d.mapPopups;
            e.autoDecline = d.autoDecline;
            e.aiOffers = d.aiOffers;
            e.rollHighlight = d.rollHighlight;
        }
    }
    const bool changed = !samePage(e, settings);
    if (changed) gfx.text("Changes are not applied yet.", x + w - 430, by - 24, Color{255, 200, 120}, Font::Small);
    if (gfx.button(in, x + w - 430, by, 130, 38, "Apply", changed)) {
        const bool display = settings.fullscreen != e.fullscreen || settings.resW != e.resW ||
                             settings.resH != e.resH || settings.vsync != e.vsync;
        const bool sound = settings.musicVolume != e.musicVolume || settings.effectsVolume != e.effectsVolume;
        if (settings.renderer != e.renderer) pendingRenderer_ = true; // done after this frame
        copyPage(settings, e);
        if (display) applyDisplay();
        if (sound) audio.setVolumes(settings.musicVolume, settings.effectsVolume);
        saveSettings();
    }
    if (gfx.button(in, x + w - 290, by, 130, 38, "Reset", changed)) copyPage(e, settings);
    if (gfx.button(in, x + w - 150, by, 130, 38, "Close") || in.escape) showSettings_ = false; // drops unapplied changes
}

} // namespace pio
