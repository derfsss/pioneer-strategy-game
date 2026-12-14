# Pioneer Strategy Game

An island-settling strategy board game for **Windows**, **Linux** and
**AmigaOS 4**, written in C++20 with SDL 3.

Three or four players settle a hexagonal island, collect resources from dice
rolls, trade with each other and the bank, and build roads, settlements and
cities. The first player to reach 10 victory points (or the target chosen
before the game) on their own turn wins.

![Pioneer Strategy Game](docs/screenshot.png)

> **Status: beta.** The version number is `0.<build>` and is shown on the
> main menu.

## Features

- 3–4 players, in any mix of human (hot-seat) and computer players.
- Computer players at five skill levels, from Beginner to Expert. Experts
  think ahead by playing out possible futures. Optional hidden play styles
  make each opponent play differently.
- Full trading: offers to other players, counter-offers, proposals to the
  player on turn, and bank and harbour trades.
- A new random island every game, or one of six fixed, balanced preset maps,
  with an optional beginner start.
- Configurable rules: points to win, hand limit on a 7, and turn structure.
- Replays of the last game, with playback speeds and step-by-step control.
- Map information popups, dice roll highlighting, sound effects and music.
- Windowed or full-screen play at any resolution; the game scales to fit.
- Deterministic rules engine: a game replays identically on every system.

## Download and install

Release packages are on the
[Releases page](https://github.com/derfsss/pioneer-strategy-game/releases).

| System | Package | Requirements |
|---|---|---|
| Windows 10 / 11 (64-bit) | `PioneerStrategyGame-windows.zip` | none (all libraries included) |
| Linux (x86-64) | `pioneer-strategy-game-linux-x86_64.tar.gz` | SDL 3.2 or newer (e.g. Debian/Ubuntu package `libsdl3-0`) |
| AmigaOS 4.1 | `PioneerStrategyGame-amigaos4.lha` | OpenGL ES 2 or OpenGL recommended (a software renderer is also available) |

- **Windows:** unpack the zip anywhere and run `PioneerStrategyGame.exe`.
- **Linux:** unpack the archive and run `./pioneer-strategy-game` from the
  `pioneer-strategy-game` folder. To add the game to your desktop's
  application menu, run the following from inside that folder:

  ```sh
  mkdir -p ~/.local/share/applications ~/.local/share/icons/hicolor/256x256/apps
  cp pioneer-strategy-game.png ~/.local/share/icons/hicolor/256x256/apps/
  sed "s|^Exec=.*|Exec=$PWD/pioneer-strategy-game|" pioneer-strategy-game.desktop \
      > ~/.local/share/applications/pioneer-strategy-game.desktop
  ```

- **AmigaOS 4:** unpack the archive to any drawer and double-click the
  `PioneerStrategyGame` icon, or double-click `Install-PioneerStrategyGame`
  to install it in a drawer you choose (an update keeps your settings and
  saves).

The program and its `assets` folder must stay together. Only one copy of the
game runs at a time: starting a second copy brings the first to the front
(Windows, AmigaOS) or reports that it is already running (Linux).

## How to play

### Starting a game

The main menu has three areas:

- **New game:** choose 3 or 4 players and set each seat to Human or
  Computer. Click a name to rename the player. For a computer seat, click
  its skill level for a harder opponent or right-click for an easier one.
  The rules for the game are set here too (see [Game options](#game-options)).
- **Saved games:** Continue (resumes the autosave), Load saved game, and
  Watch last game.
- **Help and options:** How to play (a summary of the rules) and Settings.

Every choice on the New game page is remembered for next time.

**Who goes first:** when people are playing, each player rolls two dice in
turn (click **Roll dice** or press Space); the highest roll goes first, and
tied players roll again. Play then goes round the table in that order, which
is also the order of the player panels on the right of the screen.

### Set-up

In snake order (1-2-3-4, then 4-3-2-1), each player places a settlement and
then a road next to it. Legal places pulse on the board; click one. Each
player's second settlement collects its starting resources.

### Your turn

1. Press **Roll dice** (or Space). Every settlement next to a tile showing
   the rolled number collects one resource from it; a city collects two.
2. Trade and build. The build buttons show what each item costs; choose one
   and click a highlighted place on the board. Right-click cancels.
3. Press **End turn** (or Enter).

| Build | Cost | Gives |
|---|---|---|
| Road | 1 brick, 1 lumber | connects your buildings; counts toward the Longest Trail |
| Settlement | 1 brick, 1 lumber, 1 wool, 1 grain | 1 point; collects 1 resource |
| City (upgrades a settlement) | 2 grain, 3 ore | 2 points; collects 2 resources |
| Development card | 1 wool, 1 grain, 1 ore | one card from the deck |

Settlements must be at least two paths away from every other settlement or
city.

**Rolling a 7:** nobody collects. Every player holding more cards than the
hand limit (7 by default) discards half of them, rounded down. The player
who rolled then moves the **bandit** to another tile and takes a random card
from a player with a building next to it. A tile with the bandit on it
produces nothing.

### Development cards

Click a card in your hand to play it. Playable cards have a gold edge; hover
over a card to see what it does.

| Card | Effect |
|---|---|
| Ranger | Move the bandit and rob a neighbour. Counts toward the Largest Patrol. |
| Trailblazers | Build two roads for free. |
| Good Harvest | Take any two resources from the bank. |
| Market Corner | Name a resource: every other player gives you all of theirs. |
| Landmark | Worth 1 victory point. Kept hidden; counts automatically. |

**Bonus titles**, worth 2 points each, shown as cards in the holder's hand:

- **Longest Trail:** the longest continuous road of at least 5 sections.
- **Largest Patrol:** the most Rangers played, at least 3.

### Trading

On your turn, **Trade** opens the trade window:

- **With players (left):** the cards you want go in the top row, the cards
  you give in the row below. Choose which players to ask. Each may accept,
  decline or make one counter-offer; you then trade with one of them or
  withdraw.
- **With the bank (right):** 4 cards of one resource for 1 of another, or
  3:1 and 2:1 at harbours where you have a settlement or city.

On another player's turn (after their roll) the button becomes **Propose
trade**: you may propose a trade to the player on turn, up to three times a
turn.

Computer players may also make offers to you on your turn, at most one each.
They appear together in a window that does not block the board: answer them
when you like, or **Hide** the window and bring it back with the
**Trade offers** button. Offers you leave unanswered lapse at the end of
your turn. With **Auto-decline** on (the default), offers that ask for cards
you do not hold are declined for you.

### The end of the game

The game ends when a player reaches the target on their own turn. If nobody
can score any more points (which can happen with a high target on a crowded
island), the game is a draw.

The results screen shows each player's score in detail and every card they
hold. From there you can return to the menu, watch a replay of the game or
look at the final board.

### Hot-seat play

When control passes from one human player to another, a **Pass to …**
screen hides the cards until the next player clicks.

### Game options

| Option | Effect |
|---|---|
| Points to win | 5–15 (default 10). |
| Turn structure | Trade, then build (default); or trade and build in any order. |
| Hand limit | On a 7, players holding more cards than this discard half (5–15, default 7). |
| Preset map | Play on one of six fixed, balanced maps instead of a new random island. |
| Beginner start | On a preset map, every player's starting settlements and roads are already placed, and play starts with the first roll. |
| Play styles | Each computer player secretly gets a play style (see below). On by default. |

**Reset defaults** restores the standard rules; players and names are kept.

### Computer players

| Level | Plays like |
|---|---|
| Beginner | A new player: weak starting places, unplanned spending, no trade offers. |
| Easy | Makes the same mistakes less often and starts to trade. |
| Normal | Plays sensibly. |
| Hard | Plans for cities, guards against the leader, targets the leader with the bandit and races for the Longest Trail. |
| Expert | Plans its starting places and income, values harbours, drives harder bargains, and thinks ahead (below). |

On its own turn an **Expert** compares its best few moves by playing each one
out 16 times, two rounds ahead, with the hidden cards and dice dealt afresh
each time; it never sees other players' hands. The amount of thinking is
fixed rather than timed, so it plays the same on every machine. The status
line shows its progress. A decision takes about 60 ms on a modern PC and up
to a couple of seconds on slower AmigaOS systems.

With **Play styles** on, each computer player is secretly dealt one of eight
styles, and no two players at a table share one:

| Style | Approach |
|---|---|
| Balanced | The level's standard game. |
| Expander | Brick and lumber; roads early and many settlements. |
| City builder | Ore and grain; cities and development cards. |
| Aggressive | Wool, grain and ore; Rangers and the bandit aimed at the leader. |
| Cautious | Keeps a small hand and trades little. |
| Trader | Prefers harbours and makes many offers. |
| Spoiler | Contests the places others need; won't trade with a player close to winning. |
| Road builder | Races for the Longest Trail. |

Styles change how a player plays, not how well: in large test runs every
style wins a similar share of games.

### Settings

**Settings** (on the main menu, or Esc during a game) has three tabs:

- **Display:** window or full screen, resolution, renderer and vertical
  sync. The game scales to any resolution.
- **Sound:** music and effects volume.
- **Game:** computer player speed, map information popups, the dice roll
  highlight (Spotlight, Outline, or Outline + gains), auto-decline, and when
  computer players make their offers to you.

Changes take effect when you press **Apply**.

### Controls

| Key or action | Effect |
|---|---|
| Space | Roll dice |
| Enter | End turn |
| Right-click | Cancel the current build |
| Esc | Game menu (save, settings, quit) |
| F11 | Toggle full screen |
| Mouse rest on the board | Information about a tile, corner, road or harbour |
| Mouse over a player's road number | Shows that player's longest road |
| L, or the **All** / **Mine** tabs | Switch the log between every event and only the lines about you |
| Mouse wheel over the log | Scroll back through older lines |

In the log each player's name sits on a box of their colour. **Mine** shows what you
did, what was done to you (robbed, traded with, Market Corner, losing the
Longest Trail or Largest Patrol), and the turn headers over those lines.
Another player's trade offer shows only when it ends in a trade with you. It follows whoever's turn it is when several people share
the screen, and is not shown in games with no human player or in replays.

In a replay: Space plays and pauses, Left and Right step one move, Esc
leaves. Speeds x1 to x16 are on screen.

### Saves and settings

The game saves automatically at the start of every turn. Saves and settings
are kept in your user folder:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Pioneer Strategy Game\` |
| Linux | `~/.local/share/Pioneer Strategy Game/` |
| AmigaOS 4 | `ENVARC:Pioneer Strategy Game/` |

The game was previously named *Pioneer*. On first start it copies settings
and saves from the older `Pioneer` folder, if one exists, and leaves the old
folder unchanged.

## Building from source

The game needs a C++20 compiler, CMake 3.20 or newer and SDL 3.2 or newer.
The code it shares with other board and card games,
[tabletop-kit](https://github.com/derfsss/tabletop-kit), is a git submodule,
so clone with `--recurse-submodules` (or run `git submodule update --init`
in an existing clone).

```sh
git clone --recurse-submodules https://github.com/derfsss/pioneer-strategy-game.git
cd pioneer-strategy-game
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/pioneertests        # unit tests and computer-player test games
./build/pioneer-strategy-game
```

`docs/DEVELOPMENT.md` has the full instructions for Windows (MSYS2), Linux
and AmigaOS 4 (cross-compiled with Docker), how the release packages are
made, the project layout, the design of the rules engine and the test tools.

## Known limitations

- 5–6 players, expansions and network play are not available yet.
- In hot-seat games, a human who is not on turn cannot propose a trade.

## Licence

Pioneer Strategy Game is released under the BSD 3-Clause License; see
[`LICENSE`](LICENSE). Third-party components (SDL 3, the DejaVu fonts and the
Windows runtime libraries) are listed in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

All art, sound and music are original and generated by the scripts in
`tools/`.

## Gifts

Pioneer Strategy Game is free. If you would like to send a gift, please use
[paypal.me/derfsss](https://paypal.me/derfsss).

Thank you.
