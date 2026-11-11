# Playtest: several clients playing together

A small prototype for trying the factory game with several peers on one machine, or across a network. One peer hosts a listen server, the others join it, and every window draws the same factory. Back to the [README](../README.md).

## Contents

- [Running it](#running-it)
- [Playing](#playing)
- [Bots](#bots)
- [Checking a run](#checking-a-run)

## Running it

`Scripts/RunPlaytest.py` opens one window per player, tiled on the screen: the first hosts, the others join it a few seconds apart, as players joining a game in progress (the host starts alone and the others take the empty seats through a [snapshot](networking.md)).

```
python Scripts/RunPlaytest.py --engine <engine dir> --project <.uproject> --players 3
```

Build the editor target of the project first. Close the host's window or press Ctrl+C to end it.

### Script options

| Option | Meaning |
|---|---|
| `--players N` | Seats and windows (default 3) |
| `--bots K` | The last K joining windows play by themselves |
| `--host-bot` | The host does too |
| `--size WxH`, `--cols` | Window size and windows per row |
| `--port`, `--seed` | Port and seed |
| `--join-delay` | Seconds between windows |
| `--verbose` | Detailed [logging](../README.md#logging) in every window |

### By hand

Start the host with:

```
UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimPlay -DFSimPlayers=4
```

and each other peer with:

```
UnrealEditor.exe <project> /Engine/Maps/Entry -game -DFSimPlay "-ExecCmds=open <host address>"
```

Other options of `-DFSimPlay`, all optional:

- `-DFSimMinPlayers=M`: players the host waits for (default 1);
- `-DFSimSeed=S`;
- `-DFSimTerrain=H`: on the host, the terrain asset (its hash, 16 hex digits, as the bake logs it) the game is played on instead of the one the seed makes; the others need that asset (see [Terrain in a session](content-assets.md#terrain-in-a-session));
- `-DFSimMods=P,Q`: on the host, the mods (pack ids of 16 hex digits) the game uses besides the base game; the others learn them from the host (see [Mods in a session](content-assets.md#mods-in-a-session));
- Art packages: `Scripts/MakeArtPak.py` makes the pak of a mod's art, which the host sends with the mod (see Fetching a mod in [Content assets](content-assets.md#fetching-a-mod)); `Scripts/RunListenServerSmoke.py --fetch` clears what a client kept of them first;
- `-DFSimHideMods=P,Q`: on a peer, hide these installed mods (not listed, not found), as if they were not installed, so that the peer gets them from the host;
- `-DFSimHostScreen`: on the host, show the [host screen](content-assets.md#the-host-screen) to choose the mods and the seats, and host when Host is pressed, instead of hosting at once;
- `-DFSimNoThrottle`: keep a window that is not the one in front running at full speed. Windows of a playtest share a machine, and a lockstep game goes at the pace of its slowest peer, so a window slowed down for being in the background slows the others (a placement shows late until the other window is brought to the front). It turns off the engine's idling when not in front (`t.IdleWhenNotForeground`) and, on Windows, the process's power throttling and its timer-resolution throttling, and raises its priority to above normal; the log says what it managed. Whether it cures a given slowdown is seen on the status line, where the ticks a second of a background window should stay at the set rate (see [Viewing and building](factory-view.md));
- `-DFSimBot`;
- `-DFSimPlayExit=T`: report and exit after T seconds;
- `-DFSimPlayShot=<file.png>`: a screenshot three seconds before that.

The mode lives in `DFSimPlay.cpp` and, like the smoke test, does not exist in shipping builds.

## Playing

Every window is the [view](factory-view.md) of the same game.

- **Controls.** Click to place the selected building, right-click to take one down, **1** to **4** and **R** to choose and turn.
- **Status line.** The line at the top shows who you are, the tick, how far all the peers are known to agree and the number of buildings. It turns red and says so if the peers ever stop agreeing, and the game halts.
- **Owner marks.** Each building carries a small colored mark in its top left corner, the color of the player who built it: red, green, blue, yellow, magenta, cyan, orange, white for players 0 to 7. Further players repeat the colors.
- **Clashes.** Two players clicking the same tile in the same moment is fine: the order the lockstep layer agreed on decides, and the other click is refused in every window alike.

## Bots

`-DFSimBot` makes a peer play by itself, so a game of several peers can be tried without several people (`DFSimFactoryBot.h`, `DFSimView::BotCommand`).

- **What it does.** From what the factory looks like it chooses a command like a click would: mostly a miner on free ore or a belt, furnace, assembler or chest ahead of an existing building, now and then taking a building down.
- **Read-only.** A bot reads the simulation but never writes it. Its randomness is its own stream, different for each player, so the peers' choices differ while the commands go through the lockstep layer like anybody's.
- **Refusals on purpose.** Some commands are refused: another peer got there first, or a miner has no ore.
- **Tests.** `DFSim.FactoryRuntime.View.Play` tests the bot (valid commands, the same game for the same seed, a different one for another, several bots at once) and the owner marks.

## Checking a run

```
python Scripts/RunPlaytest.py ... --players 4 --bots 3 --host-bot --duration 70
```

ends by itself and checks the result:

- every peer reports (`PLAY player=... tick=... verified=... halted=... owners=...` in its log);
- none was halted by a desync;
- each knows the peers agree up to within a checkpoint or so of its last tick;
- every bot has buildings of its own standing;
- the players are 0 to N-1.

Add `--shots` for a screenshot of each window. The logs are in a folder it prints.
