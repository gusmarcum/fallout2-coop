<div align="center">

<img src="docs/logo.png" alt="Fallout 2 Co-op" width="480">

# Fallout 2 Co-op

**Play the whole of Fallout 2 with your friends, each with your own character, in one shared world.**

[![Latest release](https://img.shields.io/github/v/release/gusmarcum/fallout2-coop?label=release&color=2ea44f)](https://github.com/gusmarcum/fallout2-coop/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/gusmarcum/fallout2-coop/total?label=downloads)](https://github.com/gusmarcum/fallout2-coop/releases)
[![Build](https://github.com/gusmarcum/fallout2-coop/actions/workflows/ci-build.yml/badge.svg?branch=main)](https://github.com/gusmarcum/fallout2-coop/actions/workflows/ci-build.yml)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)
[![Licence](https://img.shields.io/badge/licence-Sustainable%20Use-blue)](LICENSE.md)
![Enclave Approved](https://img.shields.io/badge/Enclave-approved-004d1a)
[![Support on Ko-fi](https://img.shields.io/badge/Ko--fi-support%20the%20project-FF5E5B?logo=kofi&logoColor=white)](https://ko-fi.com/gusmarcum)

### [Download](https://github.com/gusmarcum/fallout2-coop/releases/latest) · [Quick start](#quick-start) · [Big mods](#playing-with-a-big-mod) · [Keys](#keys) · [Problems](#when-something-goes-wrong) · [Changelog](CHANGELOG.md)

<img src="docs/shots/horrigan.jpg" alt="Two players standing over Frank Horrigan's body on the Enclave emblem" width="611">

<sub>Two players, one world, Frank Horrigan down.</sub>

</div>

One PC runs a server that owns the world: the scripts, the fights, the conversations and the
saves. Every player opens the game, joins that server and plays their own character. You can
leave and come back later, and your character is still there with everything you had.

| | |
|---|---|
| **Players** | 2 to 8, one character each |
| **You need** | Your own Fallout 2 (Steam or GOG, US 1.02d) and 64-bit Windows 10 or 11 |
| **Big mods** | [Restoration Project](#restoration-project), [Fallout Et Tu](#fallout-et-tu) and [Fallout: Sonora](#fallout-sonora) |
| **Over the internet** | Through a VPN such as ZeroTier |
| **Price** | Free, with the full source here |

<table align="center">
  <tr>
    <td align="center"><img src="docs/shots/five-players.jpg" alt="Five player characters together on the San Francisco docks" width="430"><br><sub>Five players on the San Francisco docks</sub></td>
    <td align="center"><img src="docs/shots/navarro.jpg" alt="Two players in a cleared Navarro" width="430"><br><sub>Navarro, cleared</sub></td>
  </tr>
</table>

## Quick start

Download the zip from the **[latest release](https://github.com/gusmarcum/fallout2-coop/releases/latest)**.
Everybody uses the same version.

### If you are the host

1. **Copy your Fallout 2 folder** to a new place, for example `D:\Games\Fallout2Coop`. The copy
   is your co-op world, and your normal game stays untouched.
2. **Extract the zip into that copy**, next to `master.dat`.
3. **Double-click `fallout2-ce.exe`** and pick **Host Game**. Pick New Game, or a save to go on
   from, and type a character name when it asks. The server starts by itself and puts you in the game.
4. When you quit the game you are back on the server screen. It shows the address to send your
   friends, who is playing, and buttons to save, load an older save, or stop. Your friends can
   keep playing while you are out.

### If you are joining a friend

1. **Copy your own Fallout 2 folder** to a new place and extract the same zip into the copy.
2. **Double-click `fallout2-ce.exe`**, pick **Join Game**, type a character name, then type the
   host's address (their ZeroTier IP, for example).

The first time a name joins, you make a character. After that the same name brings back the same
character, so use the same one every time. A name can have letters, digits, `-` and `_`, but no
spaces. The game remembers your name and the address for the next time.

Screen size, full screen and the port are under **Options**. If you would rather use the two command
windows, `start-server.cmd` and `join.cmd` still work the way they always did.

> [!WARNING]
> Play over a VPN such as ZeroTier. Do not forward the game port (9300) or the admin port to the
> internet, because neither one has a password.

Windows may warn about an unknown program the first time. Choose **More info**, then **Run anyway**.

## Playing with a big mod

Three rules cover all of them:

1. **Everybody installs the same mod**, in the same version with the same options, on their own PC.
2. **The mod goes in first and the co-op zip goes in second.** Say yes when Windows asks to
   replace files.
3. **One folder is for one game.** Do not add a mod to a world you already started, and do not
   put two of these mods in one folder.

<table align="center">
  <tr>
    <td align="center"><img src="docs/shots/restoration-project.jpg" alt="Two players and a brahmin in a village from the Restoration Project" width="285"><br><sub>A village the Restoration Project adds</sub></td>
    <td align="center"><img src="docs/shots/et-tu.jpg" alt="Two players outside the door of Vault 13" width="285"><br><sub>Et Tu, outside Vault 13</sub></td>
    <td align="center"><img src="docs/shots/sonora.jpg" alt="Two players on a ruined street in Fallout: Sonora" width="285"><br><sub>Flagstaff in Sonora</sub></td>
  </tr>
</table>

| Mod | Download the tested version | What you need besides the co-op zip | Where the co-op zip goes |
|---|---|---|---|
| [Restoration Project](#restoration-project) | [RPU 2.4.34](https://github.com/BGforgeNet/Fallout2_Restoration_Project/releases/tag/v2.4.34) | Fallout 2 | next to `master.dat` |
| [Fallout Et Tu](#fallout-et-tu) | [2.0](https://github.com/rotators/Fo1in2/releases/tag/v2.0.3911) | Fallout 2 **and Fallout 1** | inside `Fallout1in2` |
| [Fallout: Sonora](#fallout-sonora) | [English 1.16.4](https://github.com/cambragol/Fallout-Sonora-English/releases/tag/1.16.4) | nothing else, it is a complete game | next to its `master.dat` |

### Restoration Project

*Fallout 2 with the content that was cut from it.*

1. Copy your Fallout 2 folder to a new place, for example `D:\Games\CoopRPU`.
2. Download `rpu_v2.4.34.zip` from the [Restoration Project](https://github.com/BGforgeNet/Fallout2_Restoration_Project/releases/tag/v2.4.34) and
   extract it into that copy.
3. Double-click `rpu-install.bat` in that folder. A black window opens and closes by itself.
4. Check that there is now a folder named `backup\rpu`. If there isn't, step 3 did not run.
5. Extract the co-op zip into the same folder.
6. Everybody starts `fallout2-ce.exe` and picks Host Game or Join Game, the same as in the
   [quick start](#quick-start).

**How to tell it worked:** host a game, then open `coop-server.log` in the game folder. It says
`21 of the mods' always-running scripts started`.
Without the mod it says 1.

[RPU 2.4.35](https://github.com/BGforgeNet/Fallout2_Restoration_Project/releases/tag/v2.4.35) came out
on 2026-12-25 and works too, and with it the line says 22. It was tried on 16 maps so far,
and 2.4.34 on all of them. Pick one, and use the same one on every PC.

### Fallout Et Tu

*The first Fallout, running in the Fallout 2 engine. You begin outside Vault 13.*

1. Copy your Fallout 2 folder to a new place, for example `D:\Games\CoopEtTu`.
2. Download `Fallout1in2.zip` from [Fallout Et Tu](https://github.com/rotators/Fo1in2/releases/tag/v2.0.3911) and extract
   it into that copy. You now have a folder `CoopEtTu\Fallout1in2`.
3. Open `Fallout1in2` and run `undat.exe`. Choose the `MASTER.DAT` **from your Fallout 1 folder**,
   choose `Fallout1in2` as the target, and let it finish.
4. Extract the co-op zip **into `Fallout1in2`**, not into the folder around it. Let it replace
   `ce.dat` and `fallout2-ce.exe`, because the mod comes with older ones.
5. Start `fallout2-ce.exe` from inside `Fallout1in2`, and pick Host Game or Join Game.

**How to tell it worked:** the menu shows the picture of the first Fallout, and after New Game
`coop-server.log` says `a new game starts on V13ent.map`. If it says
`artemple.map`, the co-op zip went into the wrong folder and you are about to play plain Fallout 2.

The mod's own options (the time limit, the party limit) are in `config\fo1_settings.ini`. Change
them before you start the world, and keep them the same on every PC.

The Vault's water really runs out here. If the game is lost, the party dies and the newest save is
loaded. The host can go back further with Load a Save on the server screen.

### Fallout: Sonora

*A separate game set in the Sonoran desert, made by fans in the Fallout 2 engine.*

1. Download `Fallout_Sonora_1.16.4E.zip` from
   [Fallout: Sonora in English](https://github.com/cambragol/Fallout-Sonora-English/releases/tag/1.16.4)
   and extract it to a new place. You get a folder `Fallout_Sonora_1_16_E`.
   Do not mix it with your Fallout 2 folder.
2. Extract the co-op zip into `Fallout_Sonora_1_16_E`.
3. Open the new folder `extras\sonora`, copy the `data` folder you find there, and paste it into
   `Fallout_Sonora_1_16_E`. Windows asks to merge the folders. Say yes.
4. Start `fallout2-ce.exe` from `Fallout_Sonora_1_16_E`, and pick Host Game or Join Game.

**How to tell it worked:** the Pip-Boy says the year is **2167**. If it says 2241, step 3 was skipped.

## What works in co-op

- **The whole story.** Any player can talk, trade, fight and finish quests, and everybody sees
  the same ending.
- **Turn-based fights together.** Every player gets their own turn and their own action points.
- **Experience for everybody.** Quests, kills and skills pay each connected player in full.
- **Trading between players.** Talk to a friend to open the trade screen with them.
- **Reviving.** A dead player gets back up when a teammate helps them. If the whole party dies,
  the newest save is loaded; after two deaths from the same save, the one
  before it.
- **Companions.** They follow the player who recruited them, and you can give them combat orders.
- **Saves.** Autosave every five minutes, plus quicksave and quickload for the whole group.
- **Chat.** Press `T`, in a fight too, or while you watch somebody else's conversation.
- **Coming and going.** Leave whenever you like. The others keep playing and your character waits.

[`docs/FEATURES.md`](docs/FEATURES.md) explains how each of these works and what was fixed to get there.

<p align="center">
  <img src="docs/shots/chat.jpg" alt="In-game chat between players shown in the message log" width="700"><br>
  <sub>Chat shows up in the message window</sub>
</p>

## Keys

Everything from the original game works. These are new or different:

| Key | What it does |
|---|---|
| `T` or `Enter` | Chat, also while somebody else is talking to an NPC. In a fight only `T`, on the travel map only `Enter` |
| `F6` / `F7` | Quicksave / quickload. `F7` takes **everybody** back to the last quicksave |
| `TAB` | Automap (not in a fight) |
| `P` | Pip-Boy (not in a fight) |
| Talk to a player | Ask them to trade |
| `M` or Offer, in a trade | Lock your offer. When both are locked, both players are asked to accept |
| `Esc`, in a trade | Leave the trade, and everything goes back |
| Use a dead player | Revive them. It is free outside a fight and costs 4 action points in one |
| Hold left click on a companion | Menu with Push |
| Combat Control, on a companion | Their combat orders |
| `Space` / `PgDn`, `PgUp` | Turn the pages of a long reply |

## When something goes wrong

| What you see | What to do |
|---|---|
| `There is no master.dat here` | The co-op zip is in the wrong folder. Extract it next to `master.dat` (for Et Tu, inside `Fallout1in2`) |
| `ce.dat is missing` | Extract the whole zip, not only the two programs |
| A friend can't connect | On the host's PC, allow `f2_server.exe` through Windows Firewall, and check that both PCs are on the same VPN |
| `Your game files differ from the host's` in a box | You and the host run different games, for example one with the Restoration Project and one without. Install what the host has |
| `Your game files are not exactly the host's` in the message window | You can play. If something looks wrong, install the same version of the mod, with the same options, as the host |
| `The host's world did not load` | Your game files are too different. Install the same game, the same mods and the same co-op release as the host |
| The game freezes for everybody | Somebody clicked inside the server window. Press `Esc` in that window |
| The game closes with an error at the start | Close any other Fallout running on that PC. Only one can run at a time |

If it is something else, open an [issue](https://github.com/gusmarcum/fallout2-coop/issues) and
attach `debug.log` from your game folder. Reports from real games help a lot.

## Updating

Everybody updates at the same time. Copy your world folder first as a backup, then extract the whole
new zip over the old files. Saves from 1.4.2 and later load.

## Known limits

- adain and I have beaten 2.0.2 together, start to finish. It was a speedrun, so we didn't do many
  side quests.
- Fallout Et Tu, Sonora and the Restoration Project: two test players run by scripts have gone from a
  new game to the ending in all three, main story only and with high-level characters. No people have
  played any of them through in co-op yet, and the side quests the Restoration Project adds have not
  been played, so expect rough edges there. Other mods have not been tried.
- The menu is new in 2.1.0. Hosting and joining through it were tried on one PC only, so if a friend
  can't join that way, use `join.cmd` and open an issue.
- The party is on one map at a time and travels together.
- A world keeps up to eight characters. A name that has joined once keeps its place, even while that
  player is away.
- One game per PC.
- The party shares one companion limit, set by the Charisma of whoever does the talking. Companions
  gain levels together with the first player, so they don't level up while that player is away.
- After a load, a companion follows the nearest player until somebody recruits them again.
- Restoration Project: the party-order hotkeys, Goris's faster robe animation and the faster walk
  of a few characters do nothing in co-op.
- Et Tu: typing a question under "Tell me about", the car's hotkey, the motion scanner's marks on
  the automap and the countdown picture in the Pip-Boy do nothing yet.

## Running your own server

Host Game in the menu is enough for most groups. It uses port 9300 and saves every five minutes. What
the server says goes to `coop-server.log`. If the menu is closed by accident the server keeps running,
and the menu finds it again when you open it.

`start-server.cmd` does the same in a window of its own, without the menu. When it starts it lists your
saves: press Enter for the newest one, type a slot number for another one, or
type `NEW` for a new game. Slots 11 to 15 are the autosaves and 16 is the quicksave.

<details>
<summary><b>Server settings</b></summary>

Set these as environment variables before starting `f2_server.exe`.

| Variable | Default | Meaning |
|---|---|---|
| `F2_SERVER_MAP` | | boot a fresh world on this map |
| `F2_SERVER_LOAD` | | restore save slot 1-16 (11-15 = autosaves, 16 = quicksave) |
| `F2_SERVER_NET` | | game port for clients |
| `F2_SERVER_CMD` | | admin console port (see below) |
| `F2_SERVER_CMD_ADDR` | `127.0.0.1` | which address the admin console listens on; the default is this PC only |
| `F2_SERVER_PACE_MS` | `0` | ms per beat; `100` is about real time |
| `F2_SERVER_HOST` | first to join | pin slot 0 (drives worldmap travel and map changes) to a player name |
| `F2_SERVER_NAME` | | name shown to clients |
| `F2_SERVER_ASK_EXIT` | off | `1` asks everybody "are you ready to go?" before one player's exit, ladder, stairs, elevator or car takes the whole party to another map; no answer in 20 seconds counts as yes |
| `F2_ANY_GAME_DATA` | off | `1` lets in somebody who runs a different game, for example without your mod; expect things to look wrong for them |
| `F2_AUTOSAVE_SECS` | `300` | autosave interval into slots 11-15; `0` = off |
| `F2_SERVER_KEEPALIVE` | on if CMD set | keep running when the last player leaves |
| `F2_GAME_DIFFICULTY` / `F2_COMBAT_DIFFICULTY` | from cfg | `0` easy, `1` normal, `2` hard |
| `F2_PARTY_XP` | on | experience pays every connected player; `0` pays the earner alone |
| `F2_MOVIES` | always on | retired; a leftover `0` in a launch file is ignored and the server says so at boot |
| `F2_TRACE_WORLD` | off | `1` prints `[world]` lines for door, container and map-state changes |
| `F2_SERVER_DEBUG_LOG` | off | `1` writes the engine's debug output to `f2_server-debug.log`, which names the step when a save or load fails |

The full list of variables and verbs, including the diagnostic ones, is in
[`DEDICATED_HOWTO.md`](DEDICATED_HOWTO.md).

</details>

<details>
<summary><b>Admin console</b></summary>

Connect to the `F2_SERVER_CMD` port with a TCP tool (telnet, nc, or a small script) and send one
command per line. Before the first player is in, it only answers `info`, `status`, `saves`, `help` and `quit`; `help` lists everything.
`start-server.cmd` leaves the console off; to turn it on, remove `rem` from its
`F2_SERVER_CMD` line.

| Command | Meaning |
|---|---|
| `status` | what is running |
| `saves` | list save slots |
| `save <1-16> [label]` | save the world (refused during combat, dialogue, travel, map change); 16 is the quicksave, `save auto` writes the next autosave |
| `load <1-16>` | restore a slot; while a world runs it is reloaded in place for everyone (the `F7` path, by number) |
| `new <map.map>` | boot a fresh world (lobby only) |
| `revive <slot>` | stand a dead player up |
| `kill <slot>` | kill a player (for testing the revive and party-wipe rules) |
| `xp <slot> <amount>` | give experience to one seat, levels included; never shared, so it is how to close a gap between two characters |
| `partyxp <slot> <amount>` | give experience the way play does: every connected player is paid once |
| `sheet [slot]` | level, experience, unspent skill points and owed perk picks per seat |
| `give <pid> <count>` | give items to the host character; `count` is stacks (boxes for ammo) |
| `gvar <index> [value]` | read or set a global script variable (quest flags) |
| `party` | list the party as the server sees it |
| `partyadd <pid>` | re-attach a companion standing on the current map (89 = John Cassidy) |
| `spawn <pid> [count] [tile] [script]` | spawn an NPC; `tile` `near` = right beside the host, -1 = a random reachable spot within 30 hexes of a player; `script` is its scripts.lst number, needed for it to talk (Vic: `spawn 0x0100003E 1 near 50`) |
| `despawnall` | remove every NPC spawned by this server run |
| `stat <slot> [stat] [value]` | read or set a seat's base SPECIAL (st pe en ch in ag lk); no stat = all seven, base and current |
| `ending` | play the ending slides and credits on every connected client |
| `say <channel> <text>` | a line to every client |
| `quit` | stop the server |

The admin port has no password, so it only answers on the PC the server runs on. If you open it with
`F2_SERVER_CMD_ADDR`, do that on a VPN or behind a firewall only.

</details>

Linux, Docker and every other setting are in [`DEDICATED_HOWTO.md`](DEDICATED_HOWTO.md).

## Building and testing

<details>
<summary><b>Building on Windows</b></summary>

Install [MSYS2](https://www.msys2.org/), open the MINGW64 shell and run:

```bash
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja git diffutils procps-ng
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
      -DCMAKE_C_FLAGS=-std=gnu17 -DCMAKE_EXE_LINKER_FLAGS="-static -static-libgcc -static-libstdc++"
cmake --build build-win --target f2_server fallout2-ce -j4
```

The two exes in `build-win` depend only on Windows system libraries. SDL2 and zlib are fetched
and built during configure. The same build runs in CI on every push
([`ci-build.yml`](.github/workflows/ci-build.yml)), with the Windows and Linux binaries
attached to each run as artifacts. Linux builds follow
[`DEDICATED_HOWTO.md`](DEDICATED_HOWTO.md).

</details>

<details>
<summary><b>Testing</b></summary>

```bash
export F2_GAME_DIR=/path/to/a/game/folder F2_BIN=$F2_GAME_DIR/fallout2-ce.exe
F2_GOLDEN_DIR=$PWD/tests/golden/server-win tests/golden/run_golden_server.sh
F2_GOLDEN_DIR=$PWD/tests/golden/legacy-win  tests/golden/run_golden.sh
```

Copy the client exe into the game folder first: it reads its config from its own directory,
and the Windows goldens were blessed on Hard difficulty. The Windows result sets live in
`tests/golden/server-win` and `legacy-win`; the Linux sets are the checked-in default. Both
suites passed on every commit up to v1.4.3. They have not been recorded again for the engine
under 2.0, which rolls its dice in another order, so no scenario matches word for word there.
2.0 was checked with the proof scripts (`tools/release_proofs.py`) and by walking the maps.

</details>

## More documentation

- [`docs/FEATURES.md`](docs/FEATURES.md): what the project adds, and how it was fixed.
- [`CHANGELOG.md`](CHANGELOG.md): what each release changed.
- [`DEDICATED_HOWTO.md`](DEDICATED_HOWTO.md): every setting and console command, Linux and Docker.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`docs/MP_PROTOCOL.md`](docs/MP_PROTOCOL.md):
  how the server, the client and the network protocol fit together.
- [`bugs/`](bugs): notes on bugs found in play, one file each.
- [`AUTHORS.md`](AUTHORS.md): what is inherited and what was written here.

## Support the project

Fallout 2 Co-op is free and will stay free, and a donation unlocks nothing. If it gave you and your
friends a good session and you want to support the time that goes into it, you can leave a tip on
[Ko-fi](https://ko-fi.com/gusmarcum).

## Credits

- **[@adainstarks](https://github.com/adainstarks)** (William Starks), testing. He played the co-op
  sessions this was built and fixed in, including the full playthrough behind 1.0.0. Nearly every
  note in [`bugs/`](bugs) began as something he or I hit in a live game.
- [Fallout 2 Community Edition](https://github.com/alexbatalov/fallout2-ce) by Alexander Batalov and
  contributors is the engine. This version is built on its continuation,
  [fallout2-ce/fallout2-ce](https://github.com/fallout2-ce/fallout2-ce), whose contributors added most
  of the sfall support that lets the big mods run.
- [Cahb/fallout2-ce-coop](https://github.com/Cahb/fallout2-ce-coop) v0.4 is what this project is
  derived from: the dedicated server, the network client and the wire protocol.
- Fallout 2 is the work of Black Isle Studios and Interplay.

No game files are included. Licence: [Sustainable Use License](LICENSE.md) (non-commercial), inherited
from Fallout 2 Community Edition.
