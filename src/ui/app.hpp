// The application: window-level state, settings, saves, and which screen is
// showing (the menu or a game).
#pragma once
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/game.hpp"
#include "tabletop/ui/app.hpp"
#include "ui/audio.hpp"
#include "ui/render.hpp"

namespace pio {

class GameScreen;

struct Settings {
    // New-game options.
    int numPlayers = 4;
    std::array<std::string, 4> names{"Player", "Emma", "Oliver", "Grace"};
    std::array<bool, 4> ai{false, true, true, true};
    std::array<int, 4> aiLevel{2, 2, 2, 2}; // 0 Beginner .. 4 Expert
    int vpToWin = 10;            // points needed to win
    bool combinedTradeBuild = false; // default: trade, then build
    int handLimit = 7;           // on a 7, anyone with more cards than this discards half
    bool presetMap = false;      // one of Pioneer's fixed maps instead of a random board
    bool beginnerStart = false;  // starting settlements and roads already placed (preset maps)
    bool aiStyles = true;        // each computer player gets a hidden play style
    // Settings page.
    int aiSpeed = 1;             // 0 slow, 1 normal, 2 fast, 3 instant
    bool fullscreen = false;
    int resW = 0, resH = 0;      // resolution for both window and full screen; 0 = automatic
    bool vsync = true;
    bool mapPopups = true;       // info popup when the mouse rests on the map
    bool logMine = false;        // the log shows only lines about you (the Mine tab, or L)
    int rollHighlight = 0;       // 0 spotlight, 1 outline, 2 outline + gains
    bool autoDecline = true;     // decline trade offers asking for cards you don't have
    int aiOffers = 1;            // computer players' trade offers on your turn: 0 off, 1 after your roll, 2 after a pause
    std::string renderer;        // SDL render driver; empty = let SDL choose
    int musicVolume = 5;         // 0..10
    int effectsVolume = 7;       // 0..10
};

using Resolution = std::pair<int, int>; // width, height

// An ordinary first name for a computer player, not already used at the table.
std::string randomName(const Settings& s, int seat);

// Player colours, by seat.
Color playerColor(int p);

// Driven by tabletop-kit's frame loop.
class App : public tabletop::Screen {
public:
    App();
    ~App() override;
    bool init(SDL_Window* w, SDL_Renderer* r);
    void handleEvent(const SDL_Event& e) override;
    void frame(double dt) override;
    bool wantsQuit() const override { return quit_; }

    void startNewGame();
    void startGame(Game g);
    void toMenu();
    void requestReplay() { pendingReplay_ = true; } // replay the game just finished, after this frame
    void requestQuit() { quit_ = true; }
    void toggleFullscreen();
    void applyDisplay();
    void openSettings();
    std::string prefOverride; // --prefs DIR: use this folder for settings and saves (tests)
    // Keeps a game for "Watch last game" (lastgame.txt), unless it is a test run or empty.
    void recordLastGame(const Game& g);
    void startReplay();
    bool settingsOpen() const { return showSettings_; }
    // The resolutions to offer: every display mode (each size once, largest first);
    // for a window, only those that fit on the desktop.
    std::vector<Resolution> resolutions(bool windowed) const;
    // The resolution a set of settings really gets (automatic or no longer offered: a sensible one).
    Resolution effectiveResolution(const Settings& s) const;

    bool save(const std::string& file, const Game& g);
    bool load(const std::string& file, Game& g, std::string* err = nullptr);
    bool saveExists(const std::string& file) const;
    void saveSettings();

    Renderer gfx;
    Input in;
    Settings settings;
    Audio audio;

    // Debugging: save a screenshot (BMP) after this many seconds, then quit.
    std::string shotPath;
    double shotAt = -1;
    // Debugging: start straight into a game (all seats computer if allAi).
    void debugStart(bool allAi, std::uint64_t seed, int speed);
    int debugHumans = -1; // --humans N: first N seats human in --play
    bool debugRun = false; // --demo/--play: never write the autosave
    // Debugging: run a UI script (see docs/DEVELOPMENT.md, "UI scripts").
    bool loadScript(const std::string& path);

private:
    void loadSettings();
    void copyOldPrefs(); // settings and saves from before the game was renamed
    void drawMenu();
    void drawSettings();
    std::string settingsText() const;
    bool tickBox(float x, float y, const std::string& label, bool on, bool enabled = true);

    SDL_Window* window_ = nullptr;
    std::string prefDir_;
    std::string savedSettings_; // settings.txt as last written
    int settingsTab_ = 0;       // 0 Display, 1 Sound, 2 Game
    bool pendingRenderer_ = false; // switch renderer at the end of this frame
    std::string rendererNote_;     // e.g. a renderer that would not start
    void useRenderer(const std::string& name);
    std::unique_ptr<GameScreen> game_;
    bool quit_ = false;
    int editingName_ = -1;
    std::string menuMessage_;
    bool showRules_ = false;
    float rulesScroll_ = 0;
    bool showSettings_ = false;
    Settings edit_; // the settings page works on this copy until Apply
    bool pendingMenu_ = false;
    bool pendingReplay_ = false;
    double clock_ = 0;
    void runScript(double dt);
    std::vector<std::string> script_;
    size_t scriptPos_ = 0;
    double scriptWait_ = 0;
    std::string scriptShot_;
};

// The rules summary shown in-game and on the menu (our own wording).
const char* rulesSummary();
// The "How to play" panel, scrolled by `scroll` (the wheel, arrow keys,
// Page Up/Down, Home/End move it). Returns false when the player closes it.
bool rulesPanel(Renderer& gfx, const Input& in, float& scroll);

} // namespace pio
