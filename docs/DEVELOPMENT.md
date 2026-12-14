# Developer guide

How to build, test and package Pioneer Strategy Game, and how the code is
organised. Player documentation is in the main [README](../README.md).

## Project layout

```
src/core/     rules engine: no SDL, deterministic, unit-tested
  types.hpp     resources, terrain, development cards, hands
  rules.hpp     RuleSet: every number the rules use (costs, deck, limits, points)
  board.*       board topology from a list of hex coordinates; the spiral
                set-up; preset maps (presets.inc)
  game.*        game state, Action, apply() / isLegal() / waitingOn()
  ai.*          computer players: five skill levels and eight play styles
                (public information and their own hand only)
  aisearch.*    the Expert's look-ahead: play-outs with hidden cards re-dealt
  save.*        text saves: seed, rules, players and the action list
  text.*        every player-visible name and the log wording
src/ui/       the game's screens on tabletop-kit: menu, settings, game screen
tests/        unit tests, computer-player test games and analysis tools
tools/art/    make_art.py (every image in assets/), make_icon.py (the icon)
tools/audio/  make_audio.py (every sound and the music)
assets/       generated art and sound
kit/          tabletop-kit (git submodule): code shared with the other board
              and card games; see below
packaging/    the icon for each system and the Linux desktop entry
docs/         this guide and the README screenshot
```

## tabletop-kit

The code that Pioneer shares with the other board and card games is in
[tabletop-kit](https://github.com/derfsss/tabletop-kit), a git submodule in
`kit/`. After cloning, and after pulling a change to the submodule, run:

```sh
git submodule update --init
```

The kit provides:

- `tabletop::core`: the seeded random number generator (`pio::Rng` adds the
  die roll);
- `tabletop::ui`: drawing, bitmap fonts, buttons and input, QOI images,
  sound, one copy at a time, the scaled window and the frame loop;
- `kit/cmake/version.cmake` (the version number) and
  `kit/cmake/amigaos4.cmake` (the AmigaOS 4 toolchain file);
- `kit/assets/`: the DejaVu Sans font atlases, copied into the program's
  `assets` folder by the build.

A change to the kit is committed and pushed to tabletop-kit first; then the
submodule pointer here is moved to it. Never push a pointer to a kit commit
that was not pushed. The kit's README has its own rules and tests.

## How the rules engine works

- Every change to the game is an `Action` passed to `apply()`, which checks
  it and refuses illegal moves. The user interface, the computer players and
  save-file replay all use the same path, so no front end can break a rule.
- `waitingOn()` returns the players who must act now. This can be more than
  the current player: after a 7, everyone over the hand limit must discard,
  and during a trade offer everyone asked must answer. The user interface
  uses it to drive both computer and human players.
- All randomness (board, dice, development deck, steals) comes from one
  seeded generator with fixed integer arithmetic, so a seed and the action
  list replay a game exactly on every platform. The computer players' code
  is built with `-ffp-contract=off`, so they make identical moves on x86 and
  PowerPC.
- Saves are text files: the seed, the rules, the players and the list of
  actions, replayed on load. Each save starts with a format version, so
  older saves keep loading.

### Extending the rules

- **Numbers and decks** live in `RuleSet`: costs, piece limits, deck mix,
  hand limit, points to win and bonus thresholds. A variant can change these
  without touching any code.
- **The board** is a `BoardLayout`: land hex coordinates plus terrain,
  number and harbour pools. `buildTopology()` derives the intersections and
  paths from any hex list, so a larger island or a sea-and-islands scenario
  only needs a new layout. Sea hexes already have a `Terrain`.
- **A new mechanic** (new pieces, cards or phases) adds an `Act`, a `Phase`
  if needed, its `legal()` and `apply()` cases, and an `Ev` for the log.
  `kMaxPlayers` is already 6.

## Building

The program is `PioneerStrategyGame.exe` on Windows, `pioneer-strategy-game`
on Linux and `PioneerStrategyGame` on AmigaOS 4. `-DPIONEER_HEADLESS=ON`
builds only the rules engine and the tests, without SDL.

Without `-DCMAKE_BUILD_TYPE` the build is a Debug build. Use
`-DCMAKE_BUILD_TYPE=Release` in a separate build folder for releases; the
tests give identical results either way.

### Version number

Every build sets the version to `0.<number of commits>`
(`git rev-list --count HEAD`), with the date of the last commit; see
`kit/cmake/version.cmake`. It is shown on the main menu and in the AmigaOS
version string (`$VER: PioneerStrategyGame 0.N (DD.MM.YYYY) beta`). The
number is a count, not a decimal: 0.10 follows 0.9, as the AmigaOS
`Version` command expects. Uncommitted changes are not counted, so build
releases from a commit. The leading `0` is `PIONEER_MAJOR` in
`CMakeLists.txt`.

Where git is not available (such as the Docker builds below), pass the
values in:

```sh
-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD)
-DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)
```

A build with neither shows version `0.0`.

### Windows (MSYS2 UCRT64)

Install MSYS2 with the UCRT64 toolchain, CMake, Ninja and SDL 3
(`mingw-w64-ucrt-x86_64-sdl3`), then:

```sh
export PATH=/c/msys64/ucrt64/bin:$PATH
cmake -S . -B build/windows -G Ninja \
  -DCMAKE_MAKE_PROGRAM=C:/msys64/mingw64/bin/ninja.exe \
  -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe \
  -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe \
  -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build/windows
./build/windows/pioneertests
./build/windows/PioneerStrategyGame.exe
```

The game needs `SDL3.dll` and the MinGW runtime libraries from
`C:\msys64\ucrt64\bin`, either on the `PATH` or copied next to the program.
The program icon is compiled in from `packaging/windows/`.

### Linux

SDL 3.2 or newer is required. The release build is made in a Debian trixie
container:

```sh
V="-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD) -DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)"
docker run --rm -v "$PWD:/src:ro" debian:trixie sh -c "
  apt-get update && apt-get install -y g++ cmake ninja-build libsdl3-dev &&
  cmake -S /src -B /tmp/b -G Ninja -DCMAKE_BUILD_TYPE=Release $V &&
  cmake --build /tmp/b && /tmp/b/pioneertests"
```

### AmigaOS 4 (cross-compiled)

```sh
V="-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD) -DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)"
docker run --rm -v "$PWD:/src:ro" -v "$PWD/build/os4:/out" walkero/amigagccondocker:os4-gcc15 sh -c "
  cmake -S /src -B /tmp/b -G Ninja -DCMAKE_TOOLCHAIN_FILE=/src/kit/cmake/amigaos4.cmake -DCMAKE_BUILD_TYPE=Release $V &&
  cmake --build /tmp/b && ppc-amigaos-strip -o /out/PioneerStrategyGame /tmp/b/PioneerStrategyGame &&
  ppc-amigaos-strip -o /out/pioneertests /tmp/b/pioneertests"
```

SDL 3 is linked statically. The program sets a 256 KB stack cookie. Only one
copy runs at a time, through a unique application.library registration.

On AmigaOS the renderer setting **Automatic** tries `opengles2`, then
`opengl`, then `software`. SDL's own first choice there, `compositing`, does
not draw filled shapes and is much slower, so it is not offered. The game
draws at most 60 frames a second on every system.

## Release packages

Each package contains the program, an `assets` folder, `README.md`,
`LICENSE` and `THIRD-PARTY-NOTICES.md`. Stage the `assets` folder by
copying `kit/assets/` (the fonts) and then `assets/` into it: 45 files. The
repository's `assets/` on its own has no fonts. (A Windows build makes the
same folder next to the program; the Docker builds make it inside the
container.)

- **Windows:** `PioneerStrategyGame-windows.zip`, a `PioneerStrategyGame`
  folder with the stripped Release `PioneerStrategyGame.exe` and `SDL3.dll`,
  `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll` and
  `libiconv-2.dll` from `C:\msys64\ucrt64\bin`. It runs without MSYS2.
- **Linux:** `pioneer-strategy-game-linux-x86_64.tar.gz`, a
  `pioneer-strategy-game` folder with the stripped Release build from the
  Debian trixie container, `pioneer-strategy-game.png` and
  `pioneer-strategy-game.desktop` from `packaging/linux/`. Folders and the
  program are mode 755 and other files 644, owned by root
  (`tar --owner=0 --group=0 --numeric-owner`).
- **AmigaOS 4:** `PioneerStrategyGame-amigaos4.lha`, a `PioneerStrategyGame`
  drawer with its icon (`packaging/amigaos4/drawer/PioneerStrategyGame.info`),
  holding the program and its icon (`packaging/amigaos4/PioneerStrategyGame.info`).
  Stage the drawer and its icon (from the AmigaOS build container, after
  `chmod 755` on the program). The release archive also holds
  `Install-PioneerStrategyGame` and its icon. It is made outside this
  repository by the Installers packaging (`Projects\Installers`), and is
  packed on an AmigaOS guest so the protection bits are kept. A plain
  `lha aq` in the container gives the drawer without the installer.

## Art, sound and icons

Everything in `assets/` (and in `kit/assets/`) is generated, and any file can be replaced by one
with the same name and size (see `assets/README.md`).

- `tools/art/make_art.py` draws every image (`python -I tools/art/make_art.py`;
  requires Pillow). With `--fonts DIR` it also renders the DejaVu Sans font
  atlases that tabletop-kit ships, into `DIR` (for a kit change; see
  `kit/assets/FONT-LICENSE.txt`).
- `tools/audio/make_audio.py` synthesises the sound effects and the music
  loop, using only the Python standard library.
- `tools/art/make_icon.py` draws the game's icon, a gold-edged hexagon with
  an island, a settlement and a flag, and writes:
  - `assets/icon.qoi`, the window icon on every system;
  - `packaging/windows/icon.ico` (16 to 256 pixels), compiled into the
    program by `packaging/windows/pioneer-strategy-game.rc`;
  - `packaging/linux/pioneer-strategy-game.png` (256 pixels);
  - the AmigaOS program icon `packaging/amigaos4/PioneerStrategyGame.info`;
  - with `--drawer-base PATH`, the AmigaOS drawer icon
    `packaging/amigaos4/drawer/PioneerStrategyGame.info`: the system's
    standard drawer icon with the game's hexagon on top. `PATH` is a copy of
    `ENVARC:Sys/def_drawer.info` from an AmigaOS 4 system; that file belongs
    to AmigaOS and is not part of this repository. Without the option, the
    committed drawer icon is left unchanged.

## Testing

`pioneertests` with no arguments runs:

- the unit tests: the 7 (discards at several hand limits), bank and harbour
  trades, trade offers, proposals and counter-offers, the spiral set-up,
  preset maps and the beginner start;
- a 400-game soak of computer players at mixed levels. After every action it
  checks that each resource still totals 19, all 25 development cards are
  accounted for, piece counts add up and the distance rule holds. Every 50th
  game is saved and reloaded to check that it replays identically. Windows,
  Linux and AmigaOS 4 must produce the same number of actions (222,638 at v0.8);
- 100 games to 15 points, which must all end in a win or a draw;
- a tournament checking that each skill level beats the one below it;
- a short look-ahead test whose output must match on every system.

### Analysis tools

| Command | Purpose |
|---|---|
| `pioneertests [GAMES]` | the default run, with GAMES soak games |
| `pioneertests duel A B N` | two level-A against two level-B computer players, N games |
| `pioneertests study N [STYLES [LEVEL]]` | N four-player games at mixed levels (or all at LEVEL 0–4), with play styles if STYLES is 1; prints how each level and style plays |
| `pioneertests trades N` | how each level answers 1:1, 2:1, 1:2 and 2:2 offers in N positions |
| `pioneertests search N [FIRST [OPP [ROLLOUTS TURNS [STYLES]]]]` | look-ahead Experts against OPP-level players, from seed FIRST |
| `pioneertests sevens SAVEFILE` | every 7 in a save: cards held, owed and discarded |
| `pioneertests inspect SAVEFILE [TURN]` | the end state of a save: road lengths and whether anyone can still score |
| `pioneertests presets N` | generates the data for N preset maps (`src/core/presets.inc`) |

### Computer player tuning

The skill levels were tuned with these tools over many thousands of games.

- **Head to head** (two against two, 4000 games each): Easy beat Beginner
  96–4%, Normal beat Easy 76–24%, Hard beat Normal 67–33%, and Expert
  (without its look-ahead) beat Hard 70–30%.
- **Mixed tables** (`study 4000`): Beginner won 0.3% of its games, Easy 8%,
  Normal 24%, Hard 38% and Expert 55%.
- **Look-ahead** (two thinking Experts against two others, same seeds): 57.5%
  against plain Experts (49.2% without thinking, 1200 games) and 67.8%
  against Hard (59.2% without, 600 games). More play-outs (32) or a longer
  horizon (3 rounds) gave no further gain. A search takes about 60 ms on a
  PC and 0.5 s on average (2 s at most) on an emulated AmigaOne.
- **Play styles:** at mixed tables (`study 10000 1`) every style won 24–27%
  of its games; at tables of a single level the spread is 19–32%.
- **Trading** (`trades 300`), share of offers accepted:

  | Offer to the computer player | Beginner | Easy | Normal | Hard | Expert |
  |---|---|---|---|---|---|
  | 1 card for 1 | 71% | 67% | 39% | 28% | 23% |
  | 2 cards for 1 (in its favour) | 85% | 82% | 80% | 78% | 75% |
  | 1 card for 2 (against it) | 26% | 24% | 19% | 15% | 13% |
  | 2 cards for 2 | 66% | 63% | 52% | 48% | 45% |

When tuning play styles, keep **Balanced** unchanged so that the tournament
line of the default test run stays identical as a regression check.

### Command-line options for testing

| Option | Effect |
|---|---|
| `--prefs DIR/` | keep settings and saves in DIR instead of the user folder (note the trailing slash) |
| `--demo SEED SPEED` | start a game with every seat a computer player |
| `--play SEED` | start a game with seat 1 human and the rest computer players |
| `--humans N` | (before `--play`) make the first N seats human |
| `--script FILE` | drive the user interface from a script (below) |
| `--shot FILE.bmp SECONDS` | save a screenshot after SECONDS and quit |
| `--renderer NAME` | start with that SDL render driver |
| `--perf` | print the average frame drawing time every 3 seconds |

`--demo` and `--play` games never write the autosave or the last game.

### UI scripts

A script has one command per line. Coordinates are in the game's 1280x720
layout.

| Command | Effect |
|---|---|
| `wait S` | wait S seconds |
| `click X Y`, `rclick X Y` | left or right click |
| `wheel X Y N` | N notches of the mouse wheel (up is positive) |
| `key space\|enter\|escape\|left\|right\|a`..`z` | press a key (`key l` switches the log tab) |
| `clickai` | click where the computer would for the waiting human |
| `clickv N`, `clicke N`, `clickh N` | click intersection, path or hex N |
| `auto [N]` | the computer makes the human's move |
| `waitturn` | answer everything else the computer's way until a human starts a turn |
| `waitask` | play the humans' moves the computer's way until a computer player's offer awaits an answer |
| `pass` | click through a "Pass to …" screen |
| `type TEXT`, `backspace` | keyboard text, e.g. for renaming |
| `discardtest` | test only: make the first human discard 4 of 8 cards |
| `citytest 0\|1` | test only: the human on turn gets city cards in the main phase; `1` also makes all their settlements cities |
| `roadtest` | test only: the human on turn, with no cards, plays a road-building card |
| `report FILE LABEL` | test only: append `LABEL:` and the phase, placement mode, log tab (`log=all\|mine`, `logOwner`, `logLines`, `logScroll`) and lit build buttons to FILE |
| `speed 0-3` | computer player speed (`--play` starts at normal speed) |
| `shot FILE.bmp` | save a screenshot |
| `quit` | quit |
