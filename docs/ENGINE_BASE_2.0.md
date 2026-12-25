# Design decisions

Where upstream built a feature in the same code we built one in, the merge cannot
choose. These are the owner's calls, recorded so the port does not quietly drift
from them and so a later reader knows they were deliberate.

Decided 2026-09-08.

## 1. Barter: keep ours, skip theirs

Upstream rewrote the barter subsystem in "Add barter hook from sfall" (#331),
replacing `_barter_move_inventory` with `barterMoveToTable`,
`inventoryWindowRenderInnerInventories` with `barterDisplayTables`, restructuring
`inventoryOpenTrade`, and adding `barterComputeTablesValue`,
`barterComputeTablesWeight`, `barterAttemptTransaction` and
`barterGetMovedQuantity`.

Our player-to-player trade drives the old barter verbs and is 1,035 lines of
wholly original code.

**Decision: our barter and trade stay. Upstream's rewrite is not carried.**

The cost is `HOOK_BARTERPRICE`, which mods can use to adjust prices. Restoration
Project does not use it, so this costs nothing for the mod support this line
exists for. The real cost is divergence from code upstream is actively
developing, which will make future merges in this area harder.

Consequence for the port: upstream's barter helpers in `inventory.cc` become
unreachable once our split owns the UI, and should be removed rather than left
as dead code.

## 2. `unwield_slot`: keep our fix, add their opcode on top

Upstream implemented the sfall `unwield_slot` opcode (#488), which removed
`_correctFidForRemovedItem` and reworked the hand and unwield paths. Our NCR
active-hand fix lives in the same code and is load-bearing: without it the NCR
police shoot a player who has holstered a weapon, because
`critter_inven_obj` answered for the wrong hand and for the wrong seat.

They are not really in conflict. Ours decides **which hand is active, per seat**.
Theirs is a **script opcode to unwield a named slot**.

**Decision: keep our per-seat logic and implement their opcode against it.**

So mods get `unwield_slot`, and NCR still behaves. `invenActiveHandFor(critter)`
stays the single answer to "which hand is this critter holding up", and the
opcode routes through it rather than around it.

## 3. Party member equipment: skip for now

Upstream added party member equipment management (#528), a trade and loot context
menu for companions (#449), and party members who can barter (#436). That is 45
references through inventory code our UI predates entirely, including
`partyTargetEquipped` and `partyBaseTarget` threaded through `_setup_inventory`.

**Decision: not carried. Our co-op already has its own trade and companion
systems.**

It is purely additive, so skipping it costs nothing today and it can be added
later as a feature in its own right rather than smuggled in through a merge.

### How it is not carried, added 2026-09-08 while landing the split

"Purely additive" stopped being free the moment the merge ran. Two functions,
`_display_body` and `_inven_from_button`, merged CLEANLY into carrying the
feature, because our side had never touched those lines and a three-way merge
takes upstream's change wherever ours is silent. A decision recorded in prose
does not survive that on its own.

**The mechanism is to carry upstream's code and never create the slots.**
`createPartySlotButtons()` is the one call not made, in `inventoryOpenLooting`.
`hasPartySlots()` is then false everywhere, `partyTargetEquipped` stays null and
`partyRightEquippedWeight` never leaves zero, so every reference upstream added
is inert and behaves exactly as our version did.

Excising it instead would mean hand-editing a growing number of upstream bodies
we otherwise adopt verbatim, and re-doing that at every merge. This way the
decision is one missing call, which is also the one line to change if the owner
ever wants the feature.

## 4. Level-up awards: both sides fixed the same bug (PROVISIONAL, needs a ruling)

Found 2026-09-08 while grafting `stat.cc`. Unlike decisions 1 to 3 this one was
not brought to the owner in advance, because it only becomes visible inside the
merge. It is written down here rather than resolved quietly.

Vanilla awards skill points and the free perk LAZILY: the next time somebody
opens the character screen. Both forks moved that into the XP funnel, for
different reasons and by different routes.

**Ours** (`pcLevelUpApply` in `stat.cc`, called from
`pcAddExperienceWithOptions`) awards per actor, to the earner, with
`perkOwedPickAdd(earner, 1)`. It exists because a dedicated server has no
character screen at all, so nobody was ever awarded a point, and because the
owed perk was a single PC-global that the first player to open their sheet
consumed for everybody.

**Theirs** (`characterEditorHandleLevelUp` -> `characterEditorGrantPerkAtLevel`
in `character_editor.cc`) awards at the same moment, for `gDude`, setting
`gCharacterEditorHasFreePerk`. It additionally honours a configurable perk
cadence (`characterEditorGetLevelsPerPerk`) and the `perk_carryover` setting.

Keeping both awards every level twice. This is the bugs/018 shape exactly: two
independent fixes for one bug, compounding silently.

**Provisional decision: keep ours, do not call theirs.** Theirs is per-gDude and
consumes the shared global our fix exists to replace, so adopting it would
reintroduce the bug it was written to fix.

**What that costs, and the open question:** upstream's configurable cadence and
perk carryover modes are lost. Both are file-static in `character_editor.cc` and
not reachable from `stat.cc`, so inheriting them means exporting them and
teaching `pcLevelUpApply` to use them. That is worth doing for a mod-capable
build, and it is a change to upstream's file rather than a merge, so it should be
a deliberate decision rather than a side effect. Owner's call.

## 5. Inventory AP cost: both sides extracted it, compose them

Found 2026-09-08 while landing the `inventory_ui.cc` split. Recorded rather than
resolved quietly, in the same spirit as decision 4, though this one has an answer
that costs nothing.

Opening the inventory in combat costs action points. Vanilla computed the cost
inline in `inventoryOpen`, hardcoded as `4 - 2 * perkGetRank(dude, QUICK_POCKETS)`.

**Ours** extracted it to `inventoryApCostApply(critter)` in `item.cc`, because a
dedicated server has to charge a named player actor for opening a screen it never
draws, and because the charge is one of three interaction charge points that a
policy switch turns off together.

**Theirs** extracted it to `inventoryGetInvenApCost()` in `inventory.cc` and made
the numbers configurable: a content-config section, plus `inventorySetInvenApCost`
for the sfall opcode. Their version reads `gDude`.

Unlike decision 4 these do not fight. Ours decides WHO is charged and whether
charging happens at all; theirs decides HOW MUCH. **Both are kept.**
`inventory.cc` gains `inventoryGetInvenApCostFor(critter)`, their computation
against a named critter, and `inventoryGetInvenApCost()` becomes the gDude form
of it. `inventoryApCostApply` asks the new one.

The gDude assumption is the only part of theirs that could not be taken. It is
the same assumption behind decision 4's `characterEditorGrantPerkAtLevel` and
behind upstream's `_gIsSteal && _inven_dude == gDude` guard on the steal roll,
which is also not adopted: on a dedicated server the actor is whichever player is
acting, and gDude is not a meaningful test.

**Settled 2026-12-24, because Fallout Et Tu needs it:** the award is still ours, and it now
honours what a script sets. Skill points per level (`pcSetSkillPointsPerLevelModifier`) and
levels per perk (`pcSetLevelsPerPerk`, both in `stat.cc`) are kept per player. The perk
carryover modes are still not carried.

## Notes from 2026-12-24

- Decision 4 (level-up award) does not block the Restoration Project. A search of its
  script source found no use of set_perk_freq, the skill point modifier or the owed-perk
  opcodes. The server logs once if some other mod asks for them.
- The Restoration Project calls set_fake_perk once (epa/epac3.ssl:291, the toaster quest at
  the EPA). Scripted perks now belong to the player whose script turn gave them, travel on
  that player's sheet row (block 'PSH3', written only when somebody has one) and are kept
  in the save. Proof: `scriptperk` in tools/client_screen_proof.py.
- The wire version is 5. The two bases do not build the same world from the same data, so a
  v1.4.3 client must be turned away at the door instead of half loading the world.
- The current base centres the inventory, talk and trade windows in the space above the
  interface bar. Proofs that click in them count from there.
- Global scripts (scripts\gl_*.int): the server has neither of the two loops that run them,
  so serverTick and the travel driver call sfall_gl_scr_process_server. A beat counts as six
  frames. dude_obj is the online players in turn; a script that calls set_critter_stat on a
  player is bound to that player from then on (kept with the sfall globals as "cp" + hash).
  Proofs: `modscripts` and `moddrink` in tools/issue_wire_proof.py, which need a game folder
  with the Restoration Project and are not part of `all`.
- Of the Restoration Project's 1515 scripts two call something this engine does not have
  (fs_seek, fs_write_short): gl_k_goris_derobing and gl_k_walking_speed, both cosmetic. The
  upstream engine has the same gap.
- The server start-up skipped two of the client's steps, and no test had seen it:
  contentConfigInit (config/game.cfg and a mod's game#patch.cfg) and sfall_ini_set_base_path
  (IniConfigFolder). When upstream adds a step to gameInitWithOptions, add it to
  server_boot.cc too, or say there why not.
- What scripts set through sfall for everybody (src/script_settings.h) goes out as event 71:
  everything after a baseline, changes each beat. It is recorded even before the serve loop
  runs, as most of it is set while the first map loads.
- EVENT_ENDGAME carries what to show (EndgamePart). With endgame_play_after_slideshow=0 the
  slides go out alone and the server waits for every player (gameMovieServerBarrierForAll).
  Films keep the older rule: the first one to skip ends it for the room.
- Et Tu proofs in tools/client_screen_proof.py: modrules, modtrait, modstory, modending. Map
  walks: tools/mod_walk.py. Run them on a fast disk with a Python that has Pillow.
- `entermap 0` opens the world map; the map numbered 0 (desert1) is reached by entering open
  desert from there.
- sfall's pickup hook runs only for gDude. The Restoration Project does not register it.
  Check Et Tu and Sonora before relying on it.
- F2_SERVER_MAP=new starts on the content config's [start] map, artemple.map without one. The
  Windows launcher uses it, so a mod's new game starts where the mod says.
- Sonora keeps its start date and version line in data\mod.cfg, which only its own engine
  reads. dist/extras/sonora has the same values in this engine's form; put it in the zip.
- Map walks on 2026-12-24 (two players, every object compared): Et Tu 89 of 90 maps, Sonora
  150 of 150, Restoration Project 168 of 169. The odd ones: Et Tu's desert0 is map 0, see
  above; the Restoration Project's rndexcow blows a low-level party up on arrival. Sonora's
  diegoa plays a film on the first visit, so only a second visit can be compared.
- A walk party does not fight back, and a fight nobody plays never ends and holds it on the
  map. mod_walk.py then goes on with a new server.
- modrules and modtrait start in Shady Sands (PROBE_START=shadyw.map): in the first cave the
  rats allow neither rest nor talk.
- Et Tu's folder has no master.dat of its own (its Fallout2.cfg says ..\master.dat), and both
  launchers refused to start there. They accept it now. The proofs start the exes directly
  and cannot see this: run the .cmd files themselves in a folder of each mod before a release.
- The `fidget` proof passes on this build and on v1.4.3 when nothing else runs. Run it alone.
