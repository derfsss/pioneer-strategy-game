// Pioneer Strategy Game: an island-settling board game for Windows, Linux and AmigaOS 4.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <string>

#include "ui/app.hpp"
#include "version.h" // generated at build time: PIONEER_VERSION, PIONEER_VERSION_DATE

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__amigaos4__)
#include <proto/exec.h>
#include <interfaces/application.h>
#include <libraries/application.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

// A named namespace, not an anonymous one: with -Wall, gcc 15 for AmigaOS
// crashes compiling this file when SingleCopy is in an anonymous namespace
// next to the stack and version cookies below.
namespace single_copy {
// Only one copy of the game runs at a time. A second copy brings the first to
// the front (Windows, AmigaOS) or says it is already running (Linux), and quits.
class SingleCopy {
public:
    bool claim() {
#if defined(_WIN32)
        mutex_ = CreateMutexW(nullptr, TRUE, L"Local\\PioneerStrategyGameSingleCopy");
        if (mutex_ && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mutex_);
            mutex_ = nullptr;
            if (HWND w = FindWindowW(L"SDL_app", L"Pioneer Strategy Game")) {
                if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
                SetForegroundWindow(w);
                return false;
            }
            tell();
            return false;
        }
        return true;
#elif defined(__amigaos4__)
        // application.library: a unique application can be registered only
        // once. A second registration fails, and the running copy is sent an
        // APPLIBMT_Unique message (see poll()), which brings its window to the
        // front. SDL registers its own (not unique) application too; ours has
        // its own name so the two don't meet.
        appBase_ = IExec->OpenLibrary("application.library", 53);
        if (appBase_) app_ = reinterpret_cast<ApplicationIFace*>(IExec->GetInterface(appBase_, "application", 2, nullptr));
        if (!app_) return true; // no application.library: run anyway
        appId_ = app_->RegisterApplication("PioneerStrategyGame", REGAPP_URLIdentifier, "pioneerstrategygame.game",
                                           REGAPP_UniqueApplication, TRUE, REGAPP_NoIcon, TRUE,
                                           REGAPP_Description, "Pioneer Strategy Game", TAG_END);
        if (!appId_) return false; // already running: that copy comes to the front
        app_->GetApplicationAttrs(appId_, APPATTR_Port, &port_, TAG_END);
        return true;
#else
        const char* dir = SDL_getenv("XDG_RUNTIME_DIR");
        std::string path = std::string(dir && *dir ? dir : "/tmp") + "/pioneer-strategy-game-" + std::to_string(getuid()) + ".lock";
        fd_ = open(path.c_str(), O_RDWR | O_CREAT, 0600);
        if (fd_ >= 0 && flock(fd_, LOCK_EX | LOCK_NB) != 0) {
            close(fd_);
            fd_ = -1;
            tell();
            return false;
        }
        return true; // no lock file possible: run anyway
#endif
    }
    ~SingleCopy() {
#if defined(_WIN32)
        if (mutex_) CloseHandle(mutex_);
#elif defined(__amigaos4__)
        if (appId_) app_->UnregisterApplication(appId_, TAG_END);
        if (app_) IExec->DropInterface(reinterpret_cast<Interface*>(app_));
        if (appBase_) IExec->CloseLibrary(appBase_);
#else
        if (fd_ >= 0) close(fd_);
#endif
    }

    // Each frame: a second copy started (AmigaOS) brings this one to the front.
    void poll(SDL_Window* window) {
#if defined(__amigaos4__)
        if (!port_) return;
        // (gcc 15 for PPC crashes comparing against the enum itself.)
        const int unique = static_cast<int>(APPLIBMT_Unique), toFront = static_cast<int>(APPLIBMT_ToFront);
        bool raise = false;
        for (Message* m = IExec->GetMsg(port_); m; m = IExec->GetMsg(port_)) {
            const int type = static_cast<int>(reinterpret_cast<ApplicationMsg*>(m)->type);
            IExec->ReplyMsg(m);
            raise = raise || type == unique || type == toFront;
        }
        if (raise) {
            SDL_RestoreWindow(window);
            SDL_RaiseWindow(window);
        }
#else
        (void)window;
#endif
    }

private:
    [[maybe_unused]] static void tell() {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Pioneer Strategy Game",
                                 "Pioneer Strategy Game is already running.", nullptr);
    }
#if defined(_WIN32)
    HANDLE mutex_ = nullptr;
#elif defined(__amigaos4__)
    Library* appBase_ = nullptr;
    ApplicationIFace* app_ = nullptr;
    uint32 appId_ = 0;
    MsgPort* port_ = nullptr;
#else
    int fd_ = -1;
#endif
};
} // namespace single_copy
using single_copy::SingleCopy;

#ifdef PIONEER_AMIGAOS4
// A bigger stack than the AmigaOS default for the recursive road search.
static const char* __attribute__((used)) stackcookie = "$STACK: 262144";
static const char* __attribute__((used)) versiontag = "$VER: PioneerStrategyGame " PIONEER_VERSION " (" PIONEER_VERSION_DATE ") beta";
#endif

int main(int argc, char** argv) {
    SingleCopy single;
    if (!single.claim()) return 0;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
#ifdef __amigaos4__
    // SDL's first choice on AmigaOS, "compositing", draws no filled shapes and
    // takes about half a second a frame here; the OpenGL renderers take
    // milliseconds. "Automatic" means this order.
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software");
#endif
    // --renderer NAME picks an SDL render driver (e.g. software, opengl, opengles2), for testing.
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == "--renderer") SDL_SetHint(SDL_HINT_RENDER_DRIVER, argv[i + 1]);
    if (!SDL_CreateWindowAndRenderer("Pioneer Strategy Game", pio::kScreenW, pio::kScreenH, SDL_WINDOW_RESIZABLE, &window,
                                     &renderer)) {
        SDL_Log("Could not open a window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderLogicalPresentation(renderer, pio::kScreenW, pio::kScreenH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(renderer, 1);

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
        // --perf: every 3 seconds, print how long a frame takes to draw (not counting the wait).
        bool perf = false;
        for (int i = 1; i < argc; ++i) perf = perf || std::string(argv[i]) == "--perf";
        Uint64 perfWork = 0, perfStart = SDL_GetTicksNS();
        int perfFrames = 0;
        Uint64 last = SDL_GetTicksNS();
        while (!app.wantsQuit()) {
            single.poll(window);
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                SDL_ConvertEventToRenderCoordinates(app.gfx.sdl(), &e);
                app.handleEvent(e);
            }
            Uint64 now = SDL_GetTicksNS();
            double dt = static_cast<double>(now - last) / 1e9;
            last = now;
            if (dt > 0.25) dt = 0.25;
            app.frame(dt);
            // At most 60 frames a second, whether or not vsync waits: a board
            // game needs no more, and it keeps the CPU free (e.g. on AmigaOS).
            const Uint64 frameNS = 1000000000ull / 60;
            Uint64 spent = SDL_GetTicksNS() - now;
            if (perf) {
                perfWork += spent;
                ++perfFrames;
                if (SDL_GetTicksNS() - perfStart > 3000000000ull) {
                    std::printf("%d frames in 3 s, %.2f ms each to draw (%s)\n", perfFrames,
                                perfWork / 1e6 / perfFrames, SDL_GetRendererName(app.gfx.sdl()));
                    std::fflush(stdout);
                    perfWork = 0;
                    perfFrames = 0;
                    perfStart = SDL_GetTicksNS();
                }
            }
            if (spent < frameNS) SDL_DelayPrecise(frameNS - spent);
        }
    }
    SDL_DestroyWindow(window); // takes the renderer with it
    SDL_Quit();
    return 0;
}
