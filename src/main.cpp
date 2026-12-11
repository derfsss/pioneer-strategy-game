// Pioneer Strategy Game: an island-settling board game for Windows, Linux and AmigaOS 4.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdint>
#include <string>

#include "tabletop/ui/app.hpp"
#include "ui/app.hpp"
#include "version.h" // generated at build time: PIONEER_VERSION, PIONEER_VERSION_DATE

#ifdef PIONEER_AMIGAOS4
// A bigger stack than the AmigaOS default for the recursive road search.
static const char* __attribute__((used)) stackcookie = "$STACK: 262144";
static const char* __attribute__((used)) versiontag = "$VER: PioneerStrategyGame " PIONEER_VERSION " (" PIONEER_VERSION_DATE ") beta";
#endif

int main(int argc, char** argv) {
    tabletop::AppInfo info;
    info.title = "Pioneer Strategy Game";
    info.id = "PioneerStrategyGame";
    info.urlId = "pioneerstrategygame.game";
    info.width = pio::kScreenW;
    info.height = pio::kScreenH;

    // Only one copy runs at a time; a second one brings the first to the front.
    tabletop::SingleCopy single(info);
    if (!single.claim()) return 0;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    // Honours --renderer NAME (e.g. software, opengl, opengles2), for testing.
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!tabletop::openWindow(info, argc, argv, &window, &renderer)) {
        SDL_Quit();
        return 1;
    }

    {
        pio::App app;
        for (int i = 1; i + 1 < argc; ++i)
            if (std::string(argv[i]) == "--prefs") app.prefOverride = argv[i + 1]; // tests: a separate prefs folder
        if (!app.init(window, renderer)) SDL_Log("Some assets failed to load; continuing.");
        // Debug options: --shot file.bmp SECONDS, --demo SEED SPEED (all AI), --play SEED
        for (int i = 1; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--shot" && i + 2 < argc) {
                app.shotPath = argv[++i];
                app.shotAt = SDL_atof(argv[++i]);
            } else if (a == "--humans" && i + 1 < argc) {
                app.debugHumans = SDL_atoi(argv[++i]);
            } else if (a == "--script" && i + 1 < argc) {
                app.loadScript(argv[++i]);
            } else if ((a == "--demo" || a == "--play") && i + 1 < argc) {
                std::uint64_t seed = SDL_strtoull(argv[++i], nullptr, 10);
                int speed = (a == "--demo" && i + 1 < argc) ? SDL_atoi(argv[++i]) : 1;
                app.debugStart(a == "--demo", seed, speed);
            }
        }
        // At most 60 frames a second; --perf prints how long a frame takes to draw.
        tabletop::runLoop(window, renderer, &single, app, argc, argv);
    }
    SDL_DestroyWindow(window); // takes the renderer with it
    SDL_Quit();
    return 0;
}
