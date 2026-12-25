# What this project adds

The short version is in the [README](../README.md).

Everything below came out of real two-player sessions, fixing mistakes left in the original
project's AI-written code. Each issue was traced by hand to its cause in the engine, fixed at
the cause, and verified against a 41-scenario regression suite before it shipped. The commit
history carries the full reasoning for each one, and the [`bugs/`](../bugs) folder records the
live-play reports with symptom, cause and fix.

## Playing together

**The whole game, start to finish.** Fallout 2 has been played from the Temple of Trials
through Frank Horrigan in co-op, ending slides and all, and the world is still there
afterwards if you want to keep going. That is what the version number means. The ending
is server-driven now rather than each client running it off its own local script
execution: the server announces it, every player sees the same sequence, and the slides
are chosen from the globals that world actually earned.

**Trading between players.** Talking to another player used to answer "That's another
player." It now proposes a trade: the other player gets a yes/no box, and on yes both
open the vanilla trade screen with each other, the world still running for everyone else.
Each side drags goods onto its own table and presses Offer to lock them; when both sides
are locked the server asks each player, in the same box the random encounters use, whether
they accept exactly what is on the two tables. Two yeses swap the tables, one no ends the
trade with everything back where it came from, and nothing can change once the question is
out, so what you read in the box is what you get. Stealing from another player is refused
at the server; the skill still works on everyone else.

**Death is a team matter.** A dead player no longer stands back up on their own: a living
teammate revives them, free out of combat and for 4 action points on their own turn in a
fight, by using their body, a healing item on it, or First Aid or Doctor. A player revived
mid-fight gets their turns back. When nobody is left standing, every client plays the
vanilla death screen and the server reloads the most recently written save, whichever slot
that is, without anyone leaving the server. A world with no save yet stands the party back
up where it fell instead.

**The party levels together.** Experience used to go to whoever earned it: the player who
talked to the quest giver, landed the killing shot or picked the lock levelled, and the
player standing next to them did not, and over a long game the characters drifted levels
apart. Every award now pays every connected player, in full and exactly once, the earner
included: quest and dialogue rewards, kills (a fight's kills are one purse, paid when it
ends), skill use, stealing, and spotting an encounter on the worldmap. Each share goes
through that player's own sheet, so Swift Learner, level-ups and perk picks stay
individual. A player who is down is paid with the rest; a player who is away is not.
`F2_PARTY_XP=0` on the server goes back to individual awards.

**One suit each.** The game places exactly one Advanced Power Armor in Navarro and one
Mk II in the oil rig's trap room, which is fair to one player and a problem for two. The
first time the server loads one of those maps it tops the locker up to one suit per seat
in the save, so nobody walks into Navarro without a disguise because their friend took
the only one. Nothing is ever removed, a revisit changes nothing, and a world that has
already been to Navarro can still hand out a suit through the admin console.

**Quicksave and quickload.** Vanilla's `F6` and `F7`, server-side. `F6` writes the server's
slot 16; `F7` reloads it in place for every connected player, through the same rebuild each
client already performs after a map change, and the game says who pressed it. It works in
combat, where it ends the fight the way single-player's does, and while dead, so a failed
steal or a lost fight can be retried. The operator's `load <n>` takes the same path while a
world runs, so restoring a slot no longer needs a server restart.

**Companion combat orders in co-op.** Vanilla's Combat Control window runs a local loop on
the machine that opens it and edits a local copy of the companion's settings, which the
server never sees, so the feature was unreachable in co-op. The Combat Control button on a
companion now opens their orders as a dialogue node served by the server: burst, run away,
weapon preference, distance, target, chem use. Pick a line to cycle it, Done to return. A
Disposition line at the top cycles the five vanilla presets (Custom, Coward, Defensive,
Aggressive, Berserk), and editing a single order switches to Custom first, as vanilla does.
Same settings, same labels, saved with the game.

**Companions know who they belong to.** The follow logic read the single-player "the
player" variable, which on a server with several players resolved to whoever the last action
left behind, usually the host. Companions beelined for the wrong person or flip-flopped
between two. Each party member now records who recruited them and follows that player,
falling back to the nearest one on the same floor. A companion standing in a doorway used to
fail every walk through it with "You cannot get there"; when party members are the only
thing in the way they now step aside and the walk is retried.

**Companions survive a map change after a load.** The map save writes party members with
their keep-on-map flags cleared and nothing re-armed them after a load, so the first map
change after restoring a world deleted every companion's body and the next load dropped them
from the party. The flags are re-armed on load, and the console gained `party` (list) and
`partyadd <pid>` (re-attach a companion standing on the current map) for worlds already hit.

## Fixed from live play

**The world survives a reconnect.** Co-op players reconnect a lot. Before, a rejoining
client came back to a map where every visited town had turned unknown again, the Pip-Boy
showed finished quests as open, and dead players stood back up. All three had the same
shape: the server knew the truth, but a joining client was only ever sent the changes that
happened after it arrived. Joins now carry the whole city table, the whole quest-variable
table, and no longer rebuild a dead player's standing pose.

**Computers and terminals work.** Every talking piece of scenery in the game, the Gecko
power plant's robot terminal among them, starts its conversation through an engine request
that only the vanilla client loop ever serviced. The dedicated server never ran that loop, so
each of those terminals silently did nothing in co-op. The server tick now services the
request, and the conversation is attributed to the player who clicked, so their answers are
accepted.

**Sound that tells you what is wrong.** The client's audio initialisation compared the SDL
result with the wrong failure value, so a refused audio device passed as open and a player
simply had no sound, with no error anywhere. The client now detects it, tries the other
audio drivers, and prints the reason on the message line if it still cannot play. Music that
died (a stall while another player joined, a movie that never resumed it) is restarted by a
watchdog instead of staying dead for the session. The watchdog also remembers a track the
client started on its own map load, so music that dies during a map change comes back
without a rejoin, and a change between two maps that share a track (Vault City's courtyard
and downtown, San Francisco's docks and Chinatown) no longer leaves the track silent for the
whole visit.

**Dialogue that works over the wire.** Stale reply options no longer draw over the new node.
Long replies page (Down, Page Down or SPACE forward, Up or Page Up back). The Review button
shows the conversation's history, which the client now records itself. Chat opens on `T`,
also in combat, where Enter is the end-combat key.

**Doors and elevators stay where they belong.** Vault-style sliding doors and elevator doors
move by per-frame art offsets that the animation accumulates into the object's position. The
headless server never animates, and the code that stepped its door frames subtracted the
wrong frames' offsets, nine pixels short per open-and-close cycle, so doors crept upward and
the drift went into every map save and every join: a Navarro door ended up 88 pixels above
its doorway. Frames now step exactly as the animation would, and every door is put back on
its frame's offsets at each map load, so existing worlds heal themselves. Elevators ask for
the floor once instead of twice, and a scripted door such as the San Francisco Brotherhood
entrance no longer opens and closes in the same beat.

**The second player gets the same game as the host.** Several things worked for the host
character and silently not for anyone else. Armor perks (the T-51b's +3 Strength and its
radiation resistance) sat behind a party-member check that only the host passed; they now
apply to every player. A player being stolen from watched their worn armor and weapons
vanish from their own screen while the server parked them; the screen keeps them. The
action-point bar could open a turn showing last turn's leftover while the server held the
full budget. An offline teammate's parked body could appear glued to the top-left corner of
the screen, above the roof. And a player's sprite now follows the hand selected on the
interface bar, as in vanilla, instead of whichever hand happened to hold a weapon.

**Guards stopped shooting the second player for a holstered gun.** Putting your weapon
away in NCR, New Reno or at the Vault City gate does not mean dropping it: you switch to
your empty hand, and a script reads the hand you are holding up. Two things broke that on
a dedicated server. The opcode asked an interface stub pinned to one hand, so swapping was
invisible to every script in the game, and the filter was applied only to the anchored
player, so everyone else reported both hands unconditionally. The second player could
comply perfectly and still get shot. Every script-facing hand reader now resolves the real
active hand, for every player.

**Small things that mattered in play.** Two-handed weapons stopped occupying both hand slots.
Arming one explosive from a stack arms one, not the stack. TAB opens the automap. Push works
on companions. A stuck wait cursor clears itself. The operator's `save` refuses at moments
when it would have failed silently, `gvar` reads or repairs a world's quest flags, and
`spawn` attaches the NPC's script so a spawned companion talks. A world whose Vault City gate
answers "You cannot get there" while standing open can be repaired with
[`tools/repair_vault_city_gate.py`](../tools/repair_vault_city_gate.py)
([bug note 008](../bugs/008-vault-city-gate-blocker.md)).

## Under the hood

**The server never waits on a slow client.** Every frame went out through a blocking send
with a five-second timeout, so a client that stopped reading its socket, which every client
does for a few seconds while it loads a new map, froze the whole world for everyone: movement
landed seconds late, queued clicks arrived in a burst, menus lagged and the music mixer
starved. Sends are now non-blocking with a per-client queue, and a client that takes nothing
for a minute is dropped instead of stalling the rest. Measured with a client that stops
reading: a 20 second freeze before, 0.2 seconds after. The server window reports a client
that has stopped draining its stream, with how much is queued for it.

**Crashes traced to their pointer.** Two heap-corruption crashes on the client had one root:
the engine merges identical inventory stacks and frees the merged object, while the network
mirror still remembered it and freed it again. Wire stacks are now mirrored as their own
slots, the engine tells the mirror about every object it frees, and a registry of live
objects turns any remaining stale pointer into a logged skip instead of a crash, with the
object named in `debug.log`. An out-of-combat input block is capped at three seconds and
names the stuck animation.

**A test harness that runs on Windows.** The engine's two golden suites, 41 headless
scenarios that replay fixed inputs and compare the resulting world state byte for byte, only
ran on Linux. Headless probes now run on Windows: exempt from the single-instance locks,
deterministic (the RNG seed no longer comes from the wall clock), and blessed against a
Windows result set. Every commit up to v1.4.3 passes both suites (see [Testing](../README.md#building-and-testing) for
2.0), and CI builds the two
shipped binaries with the same MSYS2 toolchain and flags on every push. Each feature also
ships with a headless proof script under [`tools/`](../tools) that drives a sandbox server with
fake clients: trade and death, quicksave, armor perks, the parked body, inventory, party
experience.
