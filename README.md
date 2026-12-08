# Pioneer Strategy Game

An island-settling board game for Windows, Linux and AmigaOS 4, written in
C++20 with SDL3. Players settle a hex island, collect resources from dice
rolls, trade, and build roads, settlements and cities. The first to reach 10
points (or the target set on the menu) on their own turn wins.

The rules follow the classic base-game mechanics of the genre as written in
the 2025 rulebook (6th edition): its turn order, trading with counter-offers
and proposals, the variable set-up (number discs in their lettered order
round a spiral, harbour frame pieces shuffled), the 7, the bonus titles and
winning. The 2020 rulebook and its Almanac fill in the edge cases (bank
shortages, ties for the longest road). The name, art, card names, preset
maps and all text are original; Pioneer Strategy Game does not copy the
printed starter map. (Until December 2026 the game was called just
"Pioneer"; it was renamed because another game already has that name.)

This is a **beta** (version 0.N, where N counts the commits; the menu shows
it): the base game for 3–4 players, with any mix of
human (hot-seat) and computer players. Computer players come in five skill
levels, and the game has sound effects, music, a settings page, replays and
map info popups.

## Playing

- **Menu:** the title, then two panels side by side: **New game** (the
  players and rules below, and Start game) and, on the right, **Saved
  games** (Continue, Load saved game, Watch last game) and **Help and
  options** (How to play, Settings), with Quit at the foot.
  In New game, choose 3 or 4 players and set each seat to Human or Computer.
  Click any name to type a new one. Computer seats get ordinary first names
  (**new** picks another). Each computer seat has a skill level: click it for
  harder, right-click for easier. The rules for the game:
  - the points needed to win (5–15, default 10);
  - the turn order (trade then build, as in the 2020 base rules, the
    default; or trade and build in any order, as in the 2025 rules);
  - the hand limit for a 7: anyone (the roller included) holding more cards
    than this discards half, rounded down (5–15, default 7);
  - **Preset map**: one of the game's six fixed, balanced maps, picked at
    random. Unticked, every game gets a new random board, set up as the 2025
    rules describe;
  - **Beginner start**: on a preset map, every player's two starting
    settlements and roads are already placed (seat by seat), the second
    settlements' resources are handed out, and play starts with the first
    roll. Ticking it also ticks Preset map.
  - **Play styles** (ticked by default): each computer player secretly gets
    a way of playing for the game, on top of its level. Styles are dealt
    like cards, so no two computer players at a table share one. Each style
    has its own plan, which shows from the first placement:
    - **Balanced** plays the level's own game.
    - **Expander** starts on brick and lumber, sends roads out early and
      builds settlements.
    - **City builder** starts on ore and grain (over half its starting
      income) and builds cities and development cards.
    - **Aggressive** starts on wool, grain and ore and keeps a development
      card on the go: Rangers to rob whoever is ahead, the bandit on the
      leader. It holds the Largest Patrol at the end of about half its games.
    - **Cautious** keeps its hand small and trades little.
    - **Trader** starts on harbours twice as often as the others and makes
      many offers and proposals.
    - **Spoiler** heads for the places others are reaching for, puts the
      bandit on the leader and won't trade with anyone near winning.
    - **Road builder** starts on brick and lumber and races for the Longest
      Trail, which it holds at the end of about half its games.

    Below Normal, a style only changes where the player settles; from
    Normal up it also changes what the player saves for. The style is never
    shown, so games are harder to predict. They differ in how they play
    more than how well: at tables of mixed levels (`pioneertests study
    10000 1`) every style won 24–27% of its games. At a table of four
    players of one level (`pioneertests study 6000 1 LEVEL`) the spread is
    wider, about 19–32%.

  **Reset defaults** puts these rules back to the standard ones (the players
  and names stay). Every choice on this page is saved as soon as you make it,
  so the next game starts the same way.

  If nobody can score any more points (no development cards left, no
  road, settlement or city anyone can usefully build, no Ranger in any hand),
  the game ends in a draw. This only happens with a high target on a crowded
  island: in tests at 15 points about 4 games in 100 were drawn. When nothing
  else is left to build, computer players go for the Longest Trail, play any
  Rangers they hold, and trade spare cards back to the bank rather than
  hoard them (so the bank doesn't run dry for everyone else).
- **Skill levels** (tuned by watching thousands of computer games with
  `pioneertests study`, below):
  - **Beginner** makes a new player's mistakes: picks poor starting places,
    often spends its cards on a road to nowhere or a development card
    instead of saving, discards without thinking, never offers trades,
    accepts poor deals and moves the bandit anywhere.
  - **Easy** makes the same mistakes less often and trades a little.
  - **Normal** plays sensibly.
  - **Hard** also favours ore and grain (for cities) when placing, guards
    against the leader, targets the leader with the bandit and races for the
    Longest Trail.
  - **Expert** plans its starting places for cities, keeps building roads
    toward new places while it saves for a city, keeps a road ahead of its
    next settlement, uses Rangers to rob a rival, plans by expected dice
    income, values harbours more, buys development cards with spare cards
    and sweetens trade offers.

    On its own turn an Expert also **thinks ahead**. For each move worth
    considering (its usual choice, ending the turn, and the best few things
    it can build or buy), it plays the game on two rounds, 16 times, with
    everyone playing as the ordinary computer player, and takes the move
    that comes out best on average. It never peeks: each time, the other
    players' hands, their unplayed development cards and the deck are dealt
    afresh, and the dice are new. The amount of thinking is fixed (not
    timed), so it decides the same on every machine. It thinks a little
    each frame, so the screen keeps moving; the status line shows "… is
    thinking… n%". A search takes about 60 ms on a PC and about half a
    second (up to 2 s) on an AmigaOne under QEMU, so an Expert's turns take
    longer, as the New game page warns when one is picked.

    In tests (two Experts against two others, play styles on, the same
    seeds with and without thinking ahead), it won 57.5% against plain
    Experts (49.2% without: 1200 games) and 67.8% against Hard players
    (59.2% without: 600 games), about 8 to 9 points better either way.
    Playing out more often (32 times) or further (3 rounds) didn't help.

  Hard and Expert also avoid settling on numbers they already collect on
  (Hard a little, Expert more), so one cold number doesn't stall two
  settlements. In tests (20,000 games) this made no measurable difference
  to how often they win.

  Head to head (two against two, 4000 games each) Easy beat Beginner
  96–4%, Normal beat Easy 76–24%, Hard beat Normal 67–33% and Expert
  (without its look-ahead) beat Hard 70–30%. At tables of four different
  levels (`pioneertests study 4000`) they won Beginner 0.3%, Easy 8%, Normal
  24%, Hard 38%, Expert 55% of the games they played.
- **Settings** (on the menu, and in the in-game Esc menu), in three tabs:
  - **Display:** window or full screen; resolution, one list for both (in a
    window the sizes that fit on the desktop with its border, plus the 16:9
    sizes from 1920x1080 down to 1024x576 that fit and the largest 16:9
    window that fits, at the desktop's refresh rate; in full screen every
    size the display has, at that size's highest refresh rate; **<** steps
    to a smaller size and **>** to a larger one, both wrapping round). A new window opens at 1280x720, or the largest size
    below it that fits: on a 1024x768 Workbench that is 1000x562, which
    shows the game at 78% instead of the 62% an 800x600 window gives.
    Renderer (Automatic, or any
    SDL render driver this build has, e.g. direct3d11, opengl, opengles2,
    software; the one in use is shown, and it switches without a restart);
    vertical sync.

    On AmigaOS 4, Automatic tries opengles2, then opengl, then software.
    SDL's own first choice there, "compositing", draws no filled shapes and
    took about 0.5 s a frame on an X5000 (the OpenGL renderers: well under
    one 60 Hz frame), so it is left off the list. The game draws at most 60
    frames a second on every system.
  - **Sound:** music and effects volume.
  - **Game:** computer speed; map info popups on or off; the dice roll
    highlight (below); auto-decline (on by default: a trade offer asking for
    cards you don't have is declined for you, with a note saying so);
    computer offers (Off, After your roll (the default) or After a pause: when
    the computer players' trade offers on your turn are gathered).

  Changes take effect only when you press **Apply** (which also saves them).
  **Reset** puts the page back to the settings in use. **Reset defaults**
  puts the current tab only back to the defaults (press Apply to keep that).
  **Close** (or Esc) drops anything not applied.
- **Who goes first:** a game with people in it starts with everyone rolling
  two dice, one player at a time round the table; the highest roll goes
  first, and players who tie for it roll again. Click **Roll dice** (or press
  Space) for your own roll; computer players roll by themselves. Then
  **Start** (or Space/Enter). The rolls are made when the game is set up and
  shown one at a time, so they are as random as ever and a game replays the
  same. Play then goes round the table from the first player, which is also
  the order of the player panels.
- **Set-up:** in snake order, everyone places a settlement and then a road
  next to it. Legal spots pulse; click one. The second settlement collects
  its starting resources.
- **Your turn:** press **Roll dice** (or Space). Then trade and build, and
  finish with **End turn** (or Enter). The build buttons show their cost.
  Pick one and click a highlighted spot on the board. Right-click cancels.
- **Dice roll highlight:** after each roll the board shows which tiles pay
  out. **Spotlight** (the default) dims every other tile, the roads and the
  buildings that get nothing, and draws the buildings that collect a little
  bigger. **Outline** puts a gold border round the rolled tiles; **Outline +
  gains** also puts a badge by each building that collects (the resource and
  +1, or +2 for a city). The bandit's tile never pays, so it is never
  highlighted, and it is always shown greyed. After a 7 (and whenever the
  bandit is moved) the bandit's tile is highlighted the same way, with the
  buildings next to it, so you can see who it hits.
- **Development cards:** click a card in your hand to play it. Cards you can
  play have a gold edge; hover over one to see what it does. VP cards
  ("Landmarks") count automatically.
- **Trading:** on your turn, the **Trade** button opens the trade window. On
  the left you make an offer to the other players; on the right you trade
  with the bank, at 4:1, or 3:1 or 2:1 if you have a harbour. In an offer,
  the cards you want are the top row and the cards you give the row below.
  The players to ask, and their answers, are listed in order of play, as in
  the player panels. Each player
  asked may accept, decline or make one **counter-offer** (their own terms);
  you then trade with one of them or withdraw. When you are asked, the
  answer window has **Counter-offer** too.
  On someone else's turn (after their roll) the button becomes **Propose
  trade**: you may propose a trade to the player on turn (only to them, as
  the rules say; up to three proposals a turn). The computer waits while you
  write it. You can only ever offer cards you hold.

  Computer players also offer trades to you on your turn, at most one each a
  turn. They are gathered once, straight after your roll or after a short
  pause (Settings, Game tab: Computer offers; or Off), and shown together in
  one window over the log, a tab for each, which doesn't block the board:
  keep playing and answer when you like, or **Hide** it (a "Trade offers (n)"
  button brings it back). Accept as many as you like. An offer asking for
  cards you don't hold is never shown, and one you can no longer pay for (or
  the computer player can't) is declined for you, with a note. Offers you
  leave unanswered lapse at the end of your turn.

  How a computer player trades depends on its level. Beginners never make
  offers and accept most deals; Easy and up make offers and counter-offers
  (up to three offers a turn, never the same terms twice: a later try
  offers or asks for something else, or sweetens the deal); Hard and Expert
  drive harder bargains, and an Expert asks more of a player
  who is ahead of it on points. Offered the same trades in 300 mid-game
  positions (`pioneertests trades 300`), they accepted:

  | Offer (to the computer player) | Beginner | Easy | Normal | Hard | Expert |
  |---|---|---|---|---|---|
  | 1 card for 1                   | 71% | 67% | 39% | 28% | 23% |
  | 2 cards for 1 (in its favour)  | 85% | 82% | 80% | 78% | 75% |
  | 1 card for 2 (against it)      | 26% | 24% | 19% | 15% | 13% |
  | 2 cards for 2                  | 66% | 63% | 52% | 48% | 45% |

  Many of the rest got a counter-offer (from Easy up), most of all at Expert.
- **Hot-seat:** when control passes from one human to another, a "Pass to
  …" screen hides the hands until the next player clicks.
- **Map info:** rest the mouse on the map for a second to see what is under
  it: a hex (what it produces, how often, who has built on it, the bandit),
  a corner (what it would collect, harbours, whether it can be built on), a
  path or road, or a harbour (its rate). If it can be built, the cards it
  costs are shown along the bottom of the popup: a road, a settlement, or a
  city to upgrade a settlement. Turn this off in Settings.
- **Player panels** (top right, in order of play: whoever went first at the
  top, then round the table): resource cards, development cards, Rangers
  played and longest road (hover over the road number to see that road in gold on the
  board, with any other player's building that breaks it ringed in red),
  and the pieces left to build: roads, settlements and cities.
- **Results:** when the game ends (a win or a draw) a results screen shows
  each player's score broken down (settlements, cities, Longest Trail,
  Largest Patrol, Landmark cards) and every card they hold, hidden ones
  included. It stays until you choose Back to menu, Watch replay or Look
  at the board; after looking at the board, **Results** brings it back.
- **Title cards:** the Longest Trail and Largest Patrol show in the holder's
  hand as cards worth +2.
- **Watching:** when every seat is a computer player there is nothing to
  hide, so the hand of whoever's turn it is is shown, cards and all. Points
  include Landmarks, and the log shows what was stolen and which development
  cards were bought.
- **Replays:** **Watch last game** on the menu replays the last game played
  (finished or not), move by move, with the hand of whoever's turn it is
  shown. Play it at x1, x2, x4, x8 or x16, or step through it: **Space**
  plays and pauses, **Left** and **Right** step one move back or forward,
  **Esc** leaves. At the end, Play starts it again.
- **Rules** (and How to play on the menu) shows a summary of the rules; it
  scrolls with the mouse wheel, the arrow keys, Page Up/Down and Home/End.
  **Esc** opens the menu
  (save, settings, quit). F11 toggles full screen.

The game autosaves at the start of every turn; **Continue** on the menu
resumes the autosave. The last game played is kept in `lastgame.txt` for the
replay. Saves and settings live in SDL's per-user preferences
folder: `%APPDATA%\Pioneer Strategy Game\` on Windows,
`~/.local/share/Pioneer Strategy Game/` on Linux and
`ENVARC:Pioneer Strategy Game/` on AmigaOS. On its first run the renamed game
copies the settings and saves from the old `Pioneer\Pioneer\` folder beside
it, if there are any; the old folder is left as it was.

### Names used

| Classic term | In Pioneer Strategy Game |
|---|---|
| Robber | Bandit |
| Knight | Ranger |
| Road Building | Trailblazers |
| Year of Plenty | Good Harvest |
| Monopoly | Market Corner |
| Victory Point card | Landmark |
| Longest Road / Largest Army | Longest Trail / Largest Patrol |

All of these live in one table, `src/core/text.cpp`.

## Layout

```
src/core/   rules engine: no SDL, deterministic, unit-tested
  types.hpp   resources, terrain, development cards, hands
  rules.hpp   RuleSet: every number the rules use (costs, deck, limits, VP)
  board.*     topology built from a list of hex coordinates; 2025 variable set-up, preset maps (presets.inc)
  game.*      Game state, Action, apply()/isLegal()/waitingOn()
  ai.*        computer players, five skill levels and eight play styles (public info + own hand only)
  aisearch.*  the Expert's look-ahead: play-outs with hidden cards re-dealt, fixed work, steppable
  save.*      text saves: seed + rules + players + action list, replayed on load
  text.*      every player-visible name and the log wording
src/ui/     SDL3 front end (render helpers, menu, settings, game screen, audio)
tests/      core tests and the AI-vs-AI soak test
tools/art/  make_art.py: generates every image in assets/; make_icon.py: the game's icon
tools/audio/ make_audio.py: synthesizes every sound and the music
assets/     generated placeholder art + DejaVu font atlases (see assets/README.md)
cmake/      AmigaOS 4 toolchain file; version.cmake (the version number)
packaging/  the icon for each system (from make_icon.py) and the Linux menu entry
```

### How the engine works

- Every change to the game is an `Action` passed to `apply()`, which checks
  it and refuses illegal moves. The UI, the AI and save-file replay all use
  the same path, so no front end can break a rule.
- `waitingOn()` returns the players who must act now. It can be more than
  the current player: after a 7 everyone over the hand limit must discard,
  and during an offer everyone asked must answer. The UI uses it to drive
  both computer and human players.
- All randomness (board, dice, dev deck, steals) comes from one seeded
  generator with fixed arithmetic, so a seed plus the action list replays a
  game exactly on every platform. The AI's arithmetic is built with
  `-ffp-contract=off`, so computer players also make identical moves on x86
  and PowerPC.

### Adding rules and expansions later

The engine was written with extensions in mind:

- **Numbers and decks** live in `RuleSet`: costs, piece limits, deck mix,
  hand limit, VP target, bonus thresholds. A variant can change these
  without touching any code.
- **The board** is a `BoardLayout`: land hex coordinates plus terrain,
  number and harbour pools. `buildTopology()` derives the intersections and
  paths from any hex list. A bigger island (5–6 players) or a sea-and-islands
  scenario only needs a new layout; sea hexes already have a `Terrain`.
- **A new mechanic** (new pieces, cards or phases) adds an `Act`, a `Phase`
  if it needs one, its `legal()`/`apply()` cases, and an `Ev` for the log.
  `kMaxPlayers` is already 6.
- **Save files** start with a version number, so a new format can be told
  apart from an old one (version 3 added the hand limit; older saves still
  load).

## Building

### Windows (MSYS2 UCRT64)

```sh
export PATH=/c/msys64/ucrt64/bin:$PATH
cmake -S . -B build/windows -G Ninja \
  -DCMAKE_MAKE_PROGRAM=C:/msys64/mingw64/bin/ninja.exe \
  -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe \
  -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe \
  -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build/windows
./build/windows/pioneertests     # core tests + 400-game soak
./build/windows/PioneerStrategyGame.exe
```

The program is `PioneerStrategyGame.exe` on Windows, `pioneer-strategy-game`
on Linux and `PioneerStrategyGame` on AmigaOS (the CMake target is still
called `pioneer`).

**Version number:** every build works it out as `0.<number of commits>`
(`git rev-list --count HEAD`), with the date of the last commit, in
`cmake/version.cmake`. It shows on the menu (`v0.6 beta`) and in the
AmigaOS version string (`$VER: PioneerStrategyGame 0.6 (08.12.2026) beta`).
It is a count, not a decimal: 0.10 comes after 0.9, as AmigaOS's `Version`
command expects. Uncommitted changes don't count, so build releases from a
commit. The `0` is `PIONEER_MAJOR` in `CMakeLists.txt`. Where git can't be
run (the Docker builds below), pass the count and date in with
`-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD)` and
`-DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)`;
a build with neither shows `0.0`.

Without `-DCMAKE_BUILD_TYPE` the build is a Debug build (unoptimised). For
a release, add `-DCMAKE_BUILD_TYPE=Release` and use another folder, e.g.
`build/windows-release`; the tests give the same results either way.

The game needs `SDL3.dll` and the MinGW runtime DLLs from
`C:\msys64\ucrt64\bin`, either on the PATH or copied next to it.
`-DPIONEER_HEADLESS=ON` builds only the core and tests.

### Linux

You need SDL3 3.2 or newer. It is checked in a Debian trixie container:

```sh
V="-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD) -DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)"
docker run --rm -v "$PWD:/src:ro" debian:trixie sh -c "
  apt-get update && apt-get install -y g++ cmake ninja-build libsdl3-dev &&
  cmake -S /src -B /tmp/b -G Ninja $V && cmake --build /tmp/b && /tmp/b/pioneertests"
```

### AmigaOS 4 (cross-compiled)

```sh
V="-DPIONEER_BUILD_NUMBER=$(git rev-list --count HEAD) -DPIONEER_BUILD_DATE=$(git log -1 --format=%cd --date=format:%d.%m.%Y)"
docker run --rm -v "$PWD:/src:ro" -v "$PWD/build/os4:/out" walkero/amigagccondocker:os4-gcc15 sh -c "
  cmake -S /src -B /tmp/b -G Ninja -DCMAKE_TOOLCHAIN_FILE=/src/cmake/amigaos4.cmake -DCMAKE_BUILD_TYPE=Release $V &&
  cmake --build /tmp/b && ppc-amigaos-strip -o /out/PioneerStrategyGame /tmp/b/PioneerStrategyGame &&
  ppc-amigaos-strip -o /out/pioneertests /tmp/b/pioneertests"
```

Copy `PioneerStrategyGame` and the `assets/` folder into the same drawer. Only one copy
of the game runs at a time (on every system); starting a second brings the
first to the front (Windows, AmigaOS: a unique application.library
registration), or says it is already running (Linux). SDL3 is linked
statically. The executable sets a 256 KB stack cookie.

### Release packages

Each package has the game, `assets/` and this README:

- **Windows:** `PioneerStrategyGame-windows.zip`, a `PioneerStrategyGame\`
  folder holding the Release `PioneerStrategyGame.exe` (stripped) with `SDL3.dll`, `libgcc_s_seh-1.dll`,
  `libstdc++-6.dll`, `libwinpthread-1.dll` and `libiconv-2.dll` from
  `C:\msys64\ucrt64\bin`. It runs without MSYS2 installed. The icon is built
  into the program.
- **Linux:** `pioneer-strategy-game-linux-x86_64.tar.gz`, a
  `pioneer-strategy-game/` folder: the Release
  build from the Debian trixie container (stripped). Folders and the program
  are 755 and other files 644, owned by root (`tar --owner=0 --group=0
  --numeric-owner`). It needs SDL3 installed (`libsdl3-0`). It also holds
  the icon (`pioneer-strategy-game.png`) and a menu entry
  (`pioneer-strategy-game.desktop`). To add the game to the desktop's menu,
  from inside the unpacked folder:

  ```sh
  mkdir -p ~/.local/share/applications ~/.local/share/icons/hicolor/256x256/apps
  cp pioneer-strategy-game.png ~/.local/share/icons/hicolor/256x256/apps/
  sed "s|^Exec=.*|Exec=$PWD/pioneer-strategy-game|" pioneer-strategy-game.desktop \
      > ~/.local/share/applications/pioneer-strategy-game.desktop
  ```
- **AmigaOS 4:** `PioneerStrategyGame-amigaos4.lha`, a `PioneerStrategyGame`
  drawer with its icon (`PioneerStrategyGame.info`) holding the program
  `PioneerStrategyGame` and its icon (also `PioneerStrategyGame.info`, inside
  the drawer). The icons are `packaging/amigaos4/PioneerStrategyGame.info`
  and `packaging/amigaos4/drawer/PioneerStrategyGame.info`. It is packed
  with `lha aq` in the AmigaOS build container, after `chmod 755` on the
  program.

## Art and sound

`tools/art/make_art.py` draws every image in `assets/` (run it with
`python -I tools/art/make_art.py`; it needs Pillow). Any file can be replaced
by real art with the same name and size. The fonts are DejaVu Sans, baked to
atlases; see `assets/FONT-LICENSE.txt`.

`tools/art/make_icon.py` draws the game's icon: a gold-edged hexagon with a
small island, a red settlement and a flag. It writes:

- `assets/icon.qoi`: the window icon on every system (title bar, task bar);
- `packaging/windows/icon.ico` (16 to 256 pixels), built into the `.exe`
  through `packaging/windows/pioneer.rc`;
- `packaging/linux/pioneer-strategy-game.png` (256 pixels);
- the AmigaOS icons. The program icon is the hexagon, with a gold glow when
  selected. The drawer icon is AmigaOS's plain drawer
  (`packaging/amigaos4/def_drawer.info`, copied from `ENVARC:Sys`) with the
  hexagon on top. The script puts the pictures into the icon files' ARGB
  chunks and keeps the rest of each file.

`tools/audio/make_audio.py` synthesizes the sound effects and the music loop
(an original piece, generated by the script). It uses only the Python
standard library. Any WAV can be replaced by one with the same name.

## Testing

- `pioneertests [games]` runs the unit tests, then that many AI-vs-AI games
  at mixed skill levels, then a tournament checking that each level wins
  more often than the one below it. `pioneertests duel A B N` plays two
  level-A against two level-B computers for N games. `pioneertests study N
  [1 [LEVEL]]` plays N four-player games at mixed levels, or with all four
  seats at LEVEL (0–4), with play styles if 1. For each level and each
  style it prints how that player plays:
  - wins and points;
  - its starting places: income, the share from ore and grain and from
    brick and lumber, and how many are on harbours;
  - what it builds, its trades and offers, and cards lost to 7s;
  - mistakes such as ending a turn able to build or holding a big hand
    into a 7;
  - how often it ends the game holding the Longest Trail or the Largest
    Patrol.

  `pioneertests trades N` puts the same trade offers (1 for 1, 2 for 1,
  1 for 2, 2 for 2) to a computer player at each level in N mid-game
  positions and prints how often each level accepts or counters.
  `pioneertests search N [FIRST [OPP [ROLLOUTS TURNS [STYLES]]]]` plays N
  games of two Experts that think ahead against two OPP-level players
  (default: Experts that don't), starting at seed FIRST so slices can run
  side by side, and prints the wins and how long a search takes.
  After every action it checks that every resource still totals 19, the
  25 development cards are all accounted for, the piece counts add up and
  the distance rule holds. Every 50th game is saved and reloaded to check
  that the save replays identically. Then 100 games at 15 points, which must
  all end (in a win or a draw). The unit tests include the 7 (discards for
  hand limits 5, 7, 9 and 12, the roller included, nobody at the limit) and
  bank trades (4:1, 3:1 at a general harbour, 2:1 at each resource harbour,
  only your own harbours counting), preset maps and the beginner start, and
  proposals and counter-offers (only cards you hold, only to the player on
  turn, one answer each). The soak also counts offers, proposals and
  counter-offers, and requires each to happen. On Windows, Linux and
  AmigaOS 4 (QEMU) the 400-game soak gives the same 232,709 actions.
- `pioneertests sevens SAVEFILE` replays a save and reports every 7: each
  player's cards, what they owed and what they discarded.
- `pioneertests presets N` writes the data for N preset maps
  (`src/core/presets.inc`).
- **UI scripts:** `PioneerStrategyGame --play SEED --script file.txt` plays seat 1 as
  a human, with the other seats computer players, and drives the UI from a
  script. `--humans N` (before `--play`) makes the first N seats human, for
  hot-seat tests. `PioneerStrategyGame --demo SEED SPEED` makes every seat a computer player.
  `--shot file.bmp SECONDS` saves a screenshot and quits. `--demo` and
  `--play` games never write the autosave or the last game. `--prefs DIR`
  keeps settings and saves in DIR instead of the real preferences folder.
  `--renderer NAME` starts with that SDL render driver. `--perf` prints,
  every 3 seconds, how long a frame takes to draw. `pioneertests inspect
  SAVEFILE` shows the end state of a save: road lengths (checked against a
  brute-force count) and whether anyone could still score.
  Script commands, one
  per line:
  - `wait S`
  - `click X Y` and `rclick X Y`, in 1280x720 coordinates
  - `wheel X Y N`: N notches of the mouse wheel at X Y (up is positive)
  - `key space|enter|escape|left|right`
  - `clickai`: clicks where the AI would for the waiting human
  - `clickv` / `clicke` / `clickh N`: click intersection, path or hex N
  - `auto [N]`: the AI makes the human's move
  - `waitturn`: answers everything else the AI's way until a human starts a
    turn
  - `waitask`: plays the humans' moves the AI's way until a computer
    player's trade offer is waiting for a human's answer
  - `pass`: clicks through a "Pass to ..." screen
  - `type TEXT` and `backspace`: keyboard text, e.g. for renaming
  - `discardtest`: test only, makes the first human discard 4 of 8 cards
  - `speed 0-3`
  - `shot file.bmp`
  - `quit`

## Not yet done

- 5–6 players, expansions, and network play.
- Hot-seat trading between two humans: a human who is not on turn can't
  propose a trade (the screen belongs to the player on turn), and
  human-to-human counter-offers through the "Pass to" screen haven't been
  tried.
- Harbour positions on each 2025 frame piece are approximate (the rulebook
  art is too small to place them exactly); which harbours share a piece
  follows the rulebook.
- AmigaOS 4: tested on QEMU AmigaOne and on an X5000 (Radeon RX 6500 XT)
  with the opengles2, opengl and software renderers.
