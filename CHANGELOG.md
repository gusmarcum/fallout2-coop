# Changelog

Binaries for every version are on the
[releases page](https://github.com/gusmarcum/fallout2-coop/releases). The server and every
client must run the same version.

## v2.1.0 (2026-12-27)

The game has a menu for hosting and joining now. Everybody has to update. Saves from 1.4.2 and later load.

### New

- **A menu instead of the command windows.** Start `fallout2-ce.exe` and pick Host Game or Join Game. Host Game
  lists your saves, starts the server without a window and puts you in the game. When you quit you are on
  the server screen, with the address for your friends, who is playing, and buttons to save, load an older
  save, or stop. The menu plays San Francisco's music from your own copy of the game. Et Tu and Sonora
  keep their own menu picture and music. `start-server.cmd` and `join.cmd` still work,
  and `fallout2-ce.exe --single` opens the old menu for one player.

### Fixed

- **Maps have their background noises again.** Wind, dogs, birds, gunshots in New Reno: each map played one
  when you walked in and then stayed quiet. Now they keep coming, as in the original.
- **People no longer stand frozen on a new map.** Idle animations were off after every map change until you
  opened and closed a screen such as the inventory.
- **A wrong address says so right away.** Before, you made a whole character first and only then heard that
  the server could not be reached. This also goes for `join.cmd`.
- **A web page can no longer talk to the server's admin console.** The console only listens on the host's
  own computer, but a page open in a browser there could still send it commands such as `quit`. It is off
  by default in `start-server.cmd`.

## v2.0.5 (2026-12-26)

### Fixed

- **When everybody dies, the party stays in its own journey.** After going back to an older save, or in a new
  world with old saves beside it, a party that died before the next save woke up in the newest save on disk,
  even if that was the journey they had left
  ([bugs/148](bugs/148-a-dead-party-wakes-up-in-a-journey-they-left.md)).

## v2.0.4 (2026-12-26)

Fallout Sonora from the start to the ending. Everybody has to update. Saves from 1.4.2 and later load.

### Fixed

- **Fallout Sonora: the council belongs to the player who called it.** When player 2 asked Old Man Hidalgo
  for the council, the talk went to player 1
  ([bugs/145](bugs/145-the-council-goes-on-with-player-1.md)).
- **Fallout Sonora: no more two-minute stop on an empty map.** On the first trip after 35 days the engine
  played a Fallout 2 scene that Sonora does not have
  ([bugs/146](bugs/146-sonora-stops-for-frank-horrigan.md)).
- **Two players who take the same ladder no longer stand on the same spot.** The second one steps off
  beside the first, in every game
  ([bugs/147](bugs/147-two-players-on-one-spot-after-a-ladder.md)).

## v2.0.3 (2026-12-26)

Fallout Et Tu could not be finished in co-op before this. Everybody has to update. Saves from 1.4.2 and
later load.

### Fixed

- **Fallout Et Tu: elevators go where they should.** Every elevator took you to one of Fallout 2's
  maps, so nobody could reach the water chip or the Overseer. The server now reads the mod's own
  list ([bugs/139](bugs/139-elevators-of-a-mod-lead-to-fallout-2.md)).
- **You can talk to people you cannot stand next to**, like Et Tu's Overseer on his chair, or somebody
  behind a counter. You still walk up first when there is a way
  ([bugs/140](bugs/140-talk-to-somebody-you-cannot-stand-next-to.md)).
- **Fallout Et Tu: if one player gives up to a mutant, everybody is taken along.** The others were left
  behind on another floor ([bugs/141](bugs/141-one-player-gives-up-and-the-others-stay-behind.md)).
- **Fallout Et Tu: the countdown and the ending no longer stop if player 1 ever died.** Before, only loading
  a save brought them back ([bugs/142](bugs/142-the-ending-stops-if-player-1-ever-died.md)).
- **A player who arrives dead in a town keeps the bag.** In a town nobody had visited for six days, the body
  of player 2 and up was cleared away like an old corpse and everything they carried lay on the ground,
  story items too ([bugs/144](bugs/144-a-dead-player-is-cleared-away-as-an-old-corpse.md)).
- **Fallout Sonora: the four pieces of the treasure map can be split between the players.** They only counted
  when player 1 carried all of them ([bugs/143](bugs/143-the-treasure-map-pieces-only-count-on-player-1.md)).

## v2.0.2 (2026-12-25)

Everybody has to update. Saves from 1.4.2 and later load.

### Changed

- **The game says why it is closing.** When the connection is lost, the server stops, or the
  server will not let you in because that name is already playing, a box says so and what to do.
  The window just vanished before.
- **A server and a game of different releases say so.** From this release on the server tells each
  game which release it is, and a box names both when they differ.
- **A friend with another game is told so.** Somebody without the host's mod sat on a black screen
  for good, or got in with other data and no word. When the two run different games (plain Fallout
  2, the Restoration Project, Et Tu, Sonora) a box now names both, before they make a character,
  and the server says why they left. The same game in another version or with other files still
  gets in, with one line in the message window saying so. A world that will not load ends in a box
  too. Language, sound and screen settings do not count.
- **A new player who joins during a fight is told to wait.** Their screen says they will join when
  the fight is over, instead of showing the first player's bar with nothing working, and the
  others get a line saying who is waiting.
- **Someone joining no longer ends a trade between two players.** The new player waits, is told
  why, and comes in when the trade is over.
- **A ninth character is refused with a reason.** A world holds 8. A new name got no word and
  could only watch. A box says so now and the game closes.
- **Joining while the party is on the world map no longer looks like a hang.** After a few seconds
  the black screen says you are waiting for the server and will join when the party is done
  travelling, talking or watching a movie.
- **The car asks before it takes everybody away.** With the "ask before leaving" setting on, a
  player who used the car moved the whole party to the travel map at once. Now the others are
  asked first, as at an exit.
- **"Ask before leaving" also covers ladders, stairs and elevators** that lead to another map.
- **You can chat while somebody is in a conversation.** Nobody could type under one, and anything
  said only arrived when it was over. Now everybody who watches can press `T` or Enter, the one
  who talks can press Enter, and what is said shows at the top of the screen. Enter works on the
  travel map as well. Chat in a fight no longer waits for the blows to be shown.
- **The operator's command port (`F2_SERVER_CMD`) listens on the server's own computer only.** It
  has no password. To reach it from another computer set `F2_SERVER_CMD_ADDR=0.0.0.0` (the Docker
  setup does this itself and still publishes it on the host's own address only).
- The operator's `quit` also stops the server during a conversation, a trade, a movie or a trip.
- **The launchers warn about an Et Tu zip in the wrong place.** Extracted next to Fallout1in2
  instead of into it, the game silently played plain Fallout 2.
- **The G.E.C.K. counts for the whole party.** Only the first player's pack was looked at, so when
  another player carried it nobody got the experience and the game did not record that it had been
  found. Now any player carrying it counts, once. A companion carrying it still does not.
- Other players can no longer drop the G.E.C.K., as the first player never could.

### Fixed: joining, leaving and saving

- **A party that dies right after a save no longer dies there forever.** Entering a random
  encounter saves the game, and when everybody died the server went back to that save, in front of
  the same guns, every time. Now the party gets two tries from a save and then goes one save
  further back.
- **A lost connection no longer leaves you on a dead travel map.** When the server stopped while
  the travel map was open, nothing closed it and the game had to be killed. Now the box says so,
  as everywhere else.
- **Nor on a dead barter, trade or steal screen.** Those stayed open for good after a lost
  connection.
- **The first player is safe while away.** Their character cannot leave the map like the others,
  so enemies killed it. While others play on, nothing attacks or hurts it until they are back.
- **A second login with a name already in play could crash the server.** It happened when that
  connection closed at once. The other players could be dropped with it.
- **A client started without a name can no longer take a named player's character.** It gets a
  character that belongs to nobody, or it watches.
- **A new player who joined in a fight, gave up and joined again gets a character.** They were
  left watching.
- **One connection flooding the server no longer freezes the game.**
- **Dead players are no longer stuck when the last living one leaves.** They are told who left and
  have two minutes for somebody alive to come back; if nobody does, the last save is loaded. A
  dead player who comes back first waits for a living teammate, or for the host to load a save.
- **A party wipe no longer goes back to a save where everybody is dead.** The autosave could write
  one while the death screens were up. Nobody can save a party that is all dead now.
- **A save that fails (full disk, locked file) keeps the old save in that slot.** A quicksave or
  autosave used to delete it first. A save cut off by a crash is put back when the slot is next
  used.
- **A backup file that cannot be deleted no longer costs you a save.** With a read-only save in
  the slot (one copied back from a backup, say) every later save into it failed and put the oldest
  one back.
- **Saving waits while a fighter's things are put away** (boxing, the duels, Lenny). A loaded game
  forgot whose they were.
- **Leaving, or saving and loading, in the middle of picking Tag! or Mutate! hands the perk pick
  back.** Before, perk picks were refused or the pick was lost.
- **Items on the trade table are no longer destroyed when the map changes.** The trade is
  cancelled first and everything goes back. The operator's `save` also waits for an open trade to
  end.

### Fixed: quests and conversations

- An answer clicked in a conversation while your character was still finishing a gesture was thrown
  away, and the conversation then stood still until you pressed Escape. It counts now.
- **Quest items work for every player after a trip.** An item with a script of its own, such as
  Dr. Henry's serum, went dead in the pack of anybody but the first player on the next map ("That
  does nothing.") and the job was stuck. It could also act as some other item of that map.
- **Who answers a conversation.** One an NPC starts by itself goes to the living player closest to
  them. It could go to the host across the map, to whoever last clicked a door, or to a dead
  player, and then the whole game stood still. One you open yourself (talking, using, a skill or
  an item) is yours, also when another conversation was still open.
- If the player who is talking dies or leaves, the conversation closes and the game goes on.
- Short scenes started by an answer (the Vault City Auto-Doc and others) now happen to the player
  who gave the answer, not to whoever stands closest.
- **Scenes that wait to be seen start where you are.** "Is it on screen" asked the server, which
  looks at the spot where the party came in. It now means near any living player, so scenes far
  from the entrance happen, and nobody vanishes or acts out of turn in front of you.
- A screen a scene fades to black is the same one it fades back in.
- The later attack on Vault 13 after Gruthar was lost when a player other than the first one
  reported the computer fixed.
- **Dynamite and plastic explosive can be used on things again.** The server answered "Arm the
  explosive and drop it instead", so the mine cart at the Military Base entrance and the doors
  that take a charge never got it.
- **Dangers that a map runs now reach everybody they should.** Sierra Army Depot's self-destruct
  and the hazard in its yard, the gas in the Broken Hills mine and the radiation in the toxic
  waste encounter found only one player. Each player is now hit according to where they stand and
  what they wear, as the single player was.
- **The oil rig explodes for real.** If the party is still there when the countdown ends, they die
  and the last save is loaded. The explosion movie used to play over and over and nothing else
  happened. A save with almost no time left gives you five minutes after that.
- A companion who joins on their own (Miria after the wedding, Dogmeat and others) follows the
  player they joined for, not always the first player.
- **The repaired Navarro dog is its mechanic's.** K-9, Laddie and a companion who puts himself
  back into the party (Goris) followed the first player, or whoever stood closest. They follow the
  player they joined for.
- **Your companion is not somebody else's to sell.** Metzger, Big Jesus Mordino and Barkus bought
  any companion in the party from any player. Now you can only sell the ones who follow you.
- **The Dragon's and Lo Pan's duels give the challenger their own things back.** They could go to
  another player. Dying or leaving returns them too. Only the challenger is moved into place, and
  the others watch.
- **In a San Francisco duel the watchers have no turns.** They could act in the challenger's
  fight.
- **Merk's fight with Lenny gives your weapons back to you.** A second player's weapons could end
  up with the first player. The closing talk is yours too, and your weapons come back if you die
  or leave.
- **A boxer who disconnects loses the match.** The next round used to start against an empty
  corner and the fight never ended. Now the match is closed, the boxer's gear comes back, and they
  can sign up again.
- **Exits marked "town map" work.** Some edges of an encounter map did nothing at all. They open
  the world map now.
- **Nobody arrives behind a wall any more.** With a big party, some players could be put outside a
  cave or in a closed corner and could not walk to the others.
- **A travel perk counts whoever has it.** Pathfinder, Scout, Explorer, Ranger, Cautious Nature
  and Fortune Finder did nothing unless the first player had them. The best rank among the living,
  connected players is used now.
- **A world map destination off the map is pulled back onto it.**

### Fixed: fights

- **Nobody is locked out of the fight with Frank Horrigan.** He shuts and locks his door when he sees the
  first player, and whoever was still in the hall missed the whole fight. The door now closes behind the
  whole party.
- **Enemies who cannot reach you hold up the turn less.** In a crowded place (the aliens in the
  tanker's hold, a doorway) each enemy without a way through tried again up to ten times a turn, and
  every player's game had to get through all of the tries. A round there is a second or two shorter.
- **A hit on a teammate no longer keeps a fight going.** After one player hit another in a fight,
  even with a miss, the fight often could not be ended once the enemies were dead: "Combat cannot
  end with nearby hostile creatures." Two players who fight only each other carry on as before.
- **No more "<None> attacks you."** Damage that nobody dealt, from an electric floor for example, had
  that line in front of it. What it did to you is told as before.
- **A blast among friends does not set them on each other.** A player caught by another player's
  explosion no longer attacks them on their next turn.
- **Your charge is yours.** A charge set by the second or a later player counted as the host's:
  their Demolition Expert did nothing and the host was blamed. Loading a save while a charge is
  ticking still gives it to the host.

### Fixed: characters and items

- **Dying on drugs no longer changes your character for good.** A player who was revived kept the
  gain or the loss of the drug for ever. It is now taken off at death. Characters already changed
  by this stay as they are.
- **The pariah dog's bad luck stays with the player it joined.** When another player killed the dog,
  that player got the luck back and the one with the curse stayed unlucky for good. In the
  Restoration Project the first player could be the one who lost it. The dog also no longer stands
  still for ever after a player has passed its first roll of luck.
- **A dead player's hit points stay at zero.** They went up while the others travelled or rested, and
  a critical that killed outright left the old number on the counter.
- **Dying in a fight no longer stops what wears off in time.** Withdrawal and radiation sickness
  could stay on a revived player for good.
- **Ghost works for every player.** It was judged by the light where the first player stood, and a
  player's own glow counted against everybody but the first, when sneaking and when being shot at
  in the dark.
- **Armor taken off a dead player takes its protection with it.** They kept it after being
  revived.
- **Storing your spare armor or weapon no longer stores the one you are using.** Putting a second
  copy into a locker, a body or somebody's pocket took the one you wore or held, and you kept the
  armor's protection. The spare goes now.
- **You can offer a spare armor or weapon in a player trade** while you wear or hold the same
  kind.
- **Take All no longer picks up hidden creature weapons**, such as a robot's built-in launcher.
- **A locked container cannot be emptied** by a modified client.
- **What you use from your pack is yours.** Everybody read "You read the book" or "You light the
  flare" as their own. The others now see your name in front, and are told why the clock jumped
  when you read.
- **"Rest until party healed" waits for the other players.** It was not offered, or passed no
  time, while only a teammate was hurt.
- **No resting or reading under somebody's conversation or trade.** You are told who is talking or
  trading.

### Fixed: screens

- **A door opens while the one who opened it walks on.** On the other players' screens it stayed shut,
  with people walking through it, until that player stood still for a moment.
- **The world stood still behind the elevator panel.** Your screen froze while the panel was up,
  and nothing could close it. The others move now, and the panel closes when a fight starts, the
  party leaves the map or you die.
- **A floor picked too late is refused.** An elevator panel left open could still move the whole
  party from another map or out of a fight.
- **Companions ride the elevator with everybody.** Those of the other players, and those nobody
  owns, stayed behind on a ride within one map.
- **Another player's skip did not end a movie for you.** You watched it to the end while the
  others played on.
- **A fight that starts while you are typing no longer closes the chat box.** The rest of the word
  went to the game as hotkeys and your Enter asked to end the fight. Finish the line and press
  Enter or Esc. While the box is open it also takes the keyboard from any screen that opens over
  it, so typing cannot answer a trade invitation or steer the travel map.
- **A long chat line stays visible.** Typing past the width of the screen made the whole draft
  vanish; now you see its end. A very long word in the message log goes on to the next lines
  instead of being cut off.
- **Automaps were empty again after restarting the game.** Your game keeps them now, for each
  world and character. A new world starts with empty ones.
- **The Kills list on the character sheet stayed empty.** It shows the party's kills now, also
  after joining late and after loading a save.

### Fixed: the big mods

- **The Restoration Project's "crippled" box never showed.** Each player now gets their own, above
  the message window, for their own injuries and their companions'.
- With the Restoration Project, books, diaries, maps, holodisks and food used on yourself do for
  the other players what they do for the first one.
- **The Enclave dock of the Restoration Project blows up with the rest of the oil rig.**
- **In the big mods you can lose the game again.** In Fallout Et Tu the Vault's water running out,
  Vault 13 being overrun, the Military Base or the Cathedral blowing up around you, being sealed
  in the radscorpion cave and joining the Master did nothing, and in Sonora neither did the
  explosions you have to get away from. Now the film is shown, the party dies and the newest save
  is loaded. If that save leads to the same end by itself, the party is spared the second time and
  told so; the host can start an older save with `start-server.cmd`. A world that had already got
  past such a date goes on as before.
- **Et Tu's towns are overrun when their time has passed.** Travelling never brought it about. A
  world that is already past a town's day sees the town fall on its next trip.
- **Et Tu's Night Person trait works for everybody who has it.** It was kept once for the whole
  party, so only one player got the points at night and the extra skill points for a level.
- **In Fallout Et Tu a quest item counts whoever carries it.** Its people only looked at what the
  first player and the companions had, so Cabbot's holodisk, Neal's urn, the farm parts and the
  like could not be handed over by or for anybody else.
- **A new Fallout Et Tu world can be saved on a server.** Every save failed until something in
  that folder had run the game once.

## v2.0.1 (2026-12-25)

Most of this is pull requests from [szokevarangy](https://github.com/szokevarangy), written for v1.4.3 and
brought over to the new engine. Saves from v1.4.2, v1.4.3 and v2.0.0 load unchanged.

### Changed

- **The world keeps moving behind an open screen ([#77](https://github.com/gusmarcum/fallout2-coop/pull/77)).** The other players and
  the townspeople stood still for you while you were in your inventory, Pip-Boy or character
  sheet.
- **Preferences shows the difficulty of the server you are on ([#78](https://github.com/gusmarcum/fallout2-coop/pull/78)).** The two
  difficulty knobs showed your own setting, which does nothing in co-op. They show the
  server's now and do not turn. Your own setting is left alone.
- **The host can have everybody asked before the party leaves a map ([#19](https://github.com/gusmarcum/fallout2-coop/issues/19)).** Any
  player who steps on an exit takes the whole party along. With `F2_SERVER_ASK_EXIT=1` (a
  line in `start-server.cmd`, off by default) the others get an "Are you ready to go?" box
  first. One "no" and the party stays. No answer in 20 seconds counts as yes, so somebody
  who is away can not hold everybody up. In a fight nobody is asked.
- **Stealing is the thief's own business ([#17](https://github.com/gusmarcum/fallout2-coop/issues/17), [#27](https://github.com/gusmarcum/fallout2-coop/issues/27)).** The steal screen opened for everybody and
  the world stood still until it closed. Now only the thief has it and the others play on;
  the one being robbed stands still for it. It closes when a fight breaks out, when the two
  get too far apart, or when the thief leaves. Whoever is caught is the one they go after.
- **One player boxes, the others watch ([#50](https://github.com/gusmarcum/fallout2-coop/issues/50), [#51](https://github.com/gusmarcum/fallout2-coop/issues/51)).** In New Reno the whole party was put in the
  ring and given turns. It is the one who signed up now. An ear bitten off is theirs, and so
  is the lost point of Charisma. If they die in there the match is lost and the others play on.
- **The party can fight on two floors at once ([#98](https://github.com/gusmarcum/fallout2-coop/issues/98)).** A fight only knew one floor: whoever
  was upstairs or in the cellar was skipped, or was hit by somebody a floor away. Everybody
  gets their turns now, against whoever is on their own floor.

### Fixed

- **The car stays where you parked it in New Reno ([#52](https://github.com/gusmarcum/fallout2-coop/issues/52)).** It followed the party
  from one district to the next, even on foot. As in the original, it now stands in the
  district you left it in.
- **The Alt key lights up lockers, desks, fridges and shelves ([#35](https://github.com/gusmarcum/fallout2-coop/issues/35)).** 109 of the
  115 kinds of container were skipped, because the original game marks them as "do not
  light up under the mouse".
- **Restoration Project: the cave under Modoc's outhouse lets a revived player out again
  ([#45](https://github.com/gusmarcum/fallout2-coop/issues/45)).** That mod shuts the ladder once the methane goes off with
  somebody inside, so a player who was revived down there was stuck. The charge itself works
  as in the original: light it by the rocks and climb out before it goes off.
- **The Horrigan scene can not be walked into ([#48](https://github.com/gusmarcum/fallout2-coop/issues/48)).** Players could still move and attack
  while it played. Orders are turned down until it is over.
- **Light belongs to the floor it was set on ([#37](https://github.com/gusmarcum/fallout2-coop/issues/37)).** With the party split between a street
  at night and a lit cellar, both had the light of whoever changed floors last.
- **A dead player's light goes out, and comes back with them ([#85](https://github.com/gusmarcum/fallout2-coop/issues/85)).** The glow stayed on the
  ground where they fell.
- **A Bonus Move walk is shown to its end ([#58](https://github.com/gusmarcum/fallout2-coop/issues/58)).** On the other players' screens the walker
  stopped where the regular action points ran out and jumped the rest of the way.
- **The world map stays where you scroll it ([#47](https://github.com/gusmarcum/fallout2-coop/issues/47)).** During a trip it was pulled back to the
  party. Home brings it back.
- **The Review window shows the answers that were given ([#97](https://github.com/gusmarcum/fallout2-coop/issues/97))**, also to the players who only
  watch the conversation.
- **A chest that is open closes when you click on it ([#95](https://github.com/gusmarcum/fallout2-coop/issues/95)).** It closed and was looted at the
  same time.
- **The guardian of the Temple of Trials takes everybody's things ([#94](https://github.com/gusmarcum/fallout2-coop/issues/94))**, not only those of
  the player who talks to him. The chest outside gives them back.
- **Smiley's lesson in skinning geckos counts for the whole party ([#96](https://github.com/gusmarcum/fallout2-coop/issues/96)).**
- **Laddie runs to the well, and can be talked to again ([#101](https://github.com/gusmarcum/fallout2-coop/issues/101)).** He took one step and stood.
- **Lara's gang goes in together ([#102](https://github.com/gusmarcum/fallout2-coop/issues/102)).** They left one by one, and the first one there
  started the fight alone.
- **Grisham's brahmin are guarded at night, for every player ([#99](https://github.com/gusmarcum/fallout2-coop/issues/99)).** This one was already
  right in v2.0.0; there is a check for it now.
- **The server no longer stops when something lowers a player's Strength or Endurance** and
  leaves them with more hit points than their new maximum. The operator's `stat` command
  could do that.
- **A yes/no box no longer stops the game behind it.** While the question "wants to barter
  with you" was up, that player's game stood still, and when the invitation ran out the box
  stayed until somebody clicked it.
- **An addiction belongs to the player who has it ([#93](https://github.com/gusmarcum/fallout2-coop/pull/93), [#92](https://github.com/gusmarcum/fallout2-coop/pull/92)).** When the
  second player got addicted, the game took the host for addicted as well, and curing one
  cured the other on paper. It is each player's own now, also for a mod's scripts, on the
  character sheet and across a save.
- **A drug goes on working when the party leaves the map ([#88](https://github.com/gusmarcum/fallout2-coop/pull/88)).** For everybody but
  the host it ended at the map's edge.
- **The "do you want to quit" box stays up in a fight ([#84](https://github.com/gusmarcum/fallout2-coop/pull/84)).** It was closed again
  before you could see it.
- **A container opens when you get to it ([#87](https://github.com/gusmarcum/fallout2-coop/pull/87)).** In a fight its window opened while
  you were still standing where you clicked.
- **What an enemy picks up in a fight stays on the ground until they have bent down for it
  ([#83](https://github.com/gusmarcum/fallout2-coop/pull/83)).** It vanished as they set off. One who is killed while picking something up
  falls over for everybody.
- **A revived player gets up after the helper has finished ([#100](https://github.com/gusmarcum/fallout2-coop/pull/100))**, and can not be
  made to do something else halfway up.

### For testing

- With `F2_ALLOW_MULTIPLE_INSTANCES` set, more than one client runs on the same Windows
  computer ([#64](https://github.com/gusmarcum/fallout2-coop/pull/64)).

## v2.0.0 (2026-12-24)

The engine underneath is now the current
[fallout2-ce/fallout2-ce](https://github.com/fallout2-ce/fallout2-ce) instead of the 2025
Community Edition the project started from, and with it the big mods load in co-op.
Everything v1.4.3 does is carried over. Everybody has to update: a v1.4.3 client cannot join
a server of this version, or the other way round. The old client is dropped without a message.
Checked with a save from v1.4.2, which loads unchanged.

### Changed

- **The game folder needs `ce.dat`.** The new engine keeps its own art and texts in it. It is
  in the zip and goes next to the exe. The launchers say so when it is missing.
- **Enemies are harder to stall.** The new engine fixes an enemy getting stuck when a large
  animal such as a brahmin is its target. A pack of dogs that used to stand there will now
  finish the herd and come for you.
- **A perk that a mod's script gives belongs to the player who earned it**, shows on that
  player's own character sheet, and is kept across a save. Before, one list was shared.
- **A mod's always-running scripts run on the server** (sfall's global scripts), in a new
  world as well as in a loaded one, in play and on the world map. They take the players in
  turn, so a script that looks through your pockets looks through everybody's. One that
  changes a player's stats stays with that player. Before, a new world never started them
  and a loaded one ran them once.
- **The big mods load: the Restoration Project, Fallout Et Tu and Fallout Sonora.** Two
  automated players have been on every map they use. Nobody has played one through yet.
- **What a mod changes in the rules reaches every player**: the skill limit, item numbers,
  what a perk asks for, the hours of rest, names of towns and terrain. The server also reads
  the mod's own rule file now: its experience table, damage formula, start date, first
  clothes. Without that every mod ran by Fallout 2's rules.
- **Skill points and perks per level are each player's own**, where a trait or a mod changes
  them. A bonus that depends on who you are (Night Person in Et Tu) stays with the player who
  has it.
- An ending that goes on after the slides (Et Tu's Overseer) waits until everybody has seen
  them, and the credits come after the last scene.
- **A new game starts where the mod starts it** (Et Tu at Vault 13). The server launcher
  always used the Temple of Trials.
- Screenshots are PNG files.

### Fixed

- A server no longer shuts down when a mod's map holds a critter with more hit points than
  its maximum. It says so on the console and carries on.
- An encounter that a mod's script forces on the party takes everybody to its map. It would
  have left them on a world map that took no clicks.
- In a fight, the right item shows in the hand of somebody who carries several of the same
  kind. The whole stack in the pack was taken for the one in hand.
- "Rest until morning" wakes at the hour the clock in the Pip-Boy shows, where a mod moves it.
- A mod's script that draws a window, plays a sound or fades the screen no longer stops the
  server.
- Two things on one hex could swap places in what a joining player saw, a robot lying still
  could stand up, and something a script put in somebody's pockets could not be stolen by the
  other players. All three match now.
- The cursor of a client in a window stays where it was when another window is in front. It
  jumped to the top left corner and could scroll the map.

## v1.4.3 (2026-10-14)

Fixes two things v1.4.2 broke (a trap that made you dodge ten times in a row, and healing
in a fight that did not show until the inventory was closed), a server lock in New Reno,
and more than a dozen other reports. Sixteen of the changes are pull requests from
[szokevarangy](https://github.com/szokevarangy), the first code a player has sent in.
Saves from every earlier version load unchanged (checked with a save from each of v1.3.1,
v1.3.2, v1.4.0, v1.4.1 and v1.4.2).

### Changed

- **First Aid, Doctor and Repair are limited per player
  ([issue #59](https://github.com/gusmarcum/fallout2-coop/issues/59), by szokevarangy).**
  The three successful uses a day were shared by the whole party. Each player has three
  of their own now, and the count is kept across a save.
- **The original's keys are back
  ([issue #56](https://github.com/gusmarcum/fallout2-coop/issues/56), by szokevarangy).**
  M changes the cursor, Home centers on your character, `?` shows the date, F1 opens the
  help screen, `-` and `+` change the brightness, `<` and `>` turn your character, Z
  opens the clock, and Page Up works in every list. New: R reloads the weapon in hand.
- **A companion's Combat Control menu is two pages
  ([issue #22](https://github.com/gusmarcum/fallout2-coop/issues/22), follow-up).** It
  had ten lines and the window shows eight, so "Wear your best armor" and "Done" could
  not be seen. The first page has the two one-shot lines, a line that opens the orders,
  and Done.
- **The world map opens on the party and follows it at the edge of the view
  ([issue #47](https://github.com/gusmarcum/fallout2-coop/issues/47), by szokevarangy).**
  Some players saw it open on Arroyo. During a trip it used to snap back to the party on
  every step; it now scrolls only when the party is about to leave the view, so you can
  look around the map while you travel.
- **Switching Sneak on stops your run (by szokevarangy).** A run that was already under
  way carried on in Sneak. It stops now, unless you have Silent Running.

### Fixed

- **A trap makes you flinch once
  ([issue #55](https://github.com/gusmarcum/fallout2-coop/issues/55), new in v1.4.2).**
  The Temple's spear traps ask for the dodge once for every hex their spear flies. The
  original plays the first and ignores the rest; since v1.4.2 the server sent every one,
  and you stood through seven to ten in a row.
- **A healing item used in a fight moves the counter at once
  ([issue #54](https://github.com/gusmarcum/fallout2-coop/issues/54), new in v1.4.2).**
  With the inventory open in a fight, "You gained" and the new total waited until the
  inventory was closed.
- **The stolen car's parking spot does not lock the server
  ([issue #53](https://github.com/gusmarcum/fallout2-coop/issues/53)).** Stepping onto the
  spot in New Reno opens a conversation by itself. The server had nobody down as allowed
  to answer it: the player who was shown the two lines was refused, and the server
  waited on the answer with the whole world stopped. The player who is asked is now the
  player who answers. The same fault was in every conversation a floor trigger or a used
  object opens by itself.
- **The Horrigan scene plays
  ([issue #48](https://github.com/gusmarcum/fallout2-coop/issues/48), by szokevarangy).**
  It left the party on a world map that took no clicks.
- **Bonus Move's action points are yellow
  ([issue #58](https://github.com/gusmarcum/fallout2-coop/issues/58), by szokevarangy).**
  The server told the game about them too early, as zero, and an enemy still seen
  walking when your turn began used them up on your screen.
- **Poison and radiation run for every player
  ([issue #57](https://github.com/gusmarcum/fallout2-coop/issues/57), by szokevarangy).**
  Only the player poisoned last took the damage and recovered; the others kept a status
  that never changed. The two status lights also update as soon as the value changes.
- **An enemy that picks up or throws a spear is drawn with it
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13), by szokevarangy).**
  The crouch started while the enemy was still walking and could loop, and an enemy
  that threw one spear of a stack, or took up a weapon with empty hands, was shown
  unarmed for the rest of the fight.
- **A loot window opens once (by szokevarangy).** Next to a container a click opened it
  twice, and a double click in a fight was charged twice.
- **The host gets the vault suit when another player leaves the Temple (by
  szokevarangy).**
- **A player who is dead when the party enters a map stays down (by szokevarangy).** The
  body was stood up, dead. A revived player also has their light back.
- **Gear dropped straight from a hand or armor slot shows on the ground for the player
  who dropped it (by szokevarangy).**
- **Your character's look updates behind the open inventory
  ([issue #28](https://github.com/gusmarcum/fallout2-coop/issues/28), follow-up, by
  szokevarangy).**
- **After a load the view is on your own character (by szokevarangy).**

## v1.4.2 (2026-10-03)

Fixes the black screen that kept the first player of every v1.4.1 session out
([issue #32](https://github.com/gusmarcum/fallout2-coop/issues/32)), and eighteen more
player reports. Several change behaviour you will notice (see Changed). Saves from every
earlier version load unchanged (checked with a save from each of v1.3.1, v1.3.2, v1.4.0
and v1.4.1).

### Changed

- **A click on a critter in a fight looks at it
  ([issue #31](https://github.com/gusmarcum/fallout2-coop/issues/31)).** With the arrow
  cursor the game drew the original's binoculars and then tried to talk, which the server
  refuses in a fight. The click now looks, as the icon says.
- **Running ends Sneak
  ([issue #29](https://github.com/gusmarcum/fallout2-coop/issues/29)).** Sneak stayed on at
  a run. A run now switches it off, as in the original, unless you have Silent Running.
- **Space during the enemy's turn does nothing
  ([issue #30](https://github.com/gusmarcum/fallout2-coop/issues/30)).** The server works
  out the enemy turns at once and is already waiting on you while they are still being
  shown, so a Space pressed during the show ended a turn you had not seen begin. The key
  is ignored until the show is over.
- **The armor class counter follows the original
  ([issue #24](https://github.com/gusmarcum/fallout2-coop/issues/24)).** It showed your
  unspent action points as armor all through your own turn and lost a point with each one
  you spent. It now stands still on your turn and shows the bonus once the turn is ended.
- **Companions follow their own player between floors, and remember whose they are
  ([issue #20](https://github.com/gusmarcum/fallout2-coop/issues/20),
  [issue #41](https://github.com/gusmarcum/fallout2-coop/issues/41)).** Whoever took a
  ladder or stairs pulled every companion along, and after a save and restart every
  companion followed the host. A companion now goes with the player who recruited it,
  stays put when another player changes floor, arrives beside its owner on a new map, and
  keeps its owner across a save.
- **The trade screen has the original's look and action menu, with Unload
  ([issue #38](https://github.com/gusmarcum/fallout2-coop/issues/38)).** Under the arrow
  cursor (right-click) a click on an item did nothing. It now looks at the item, and a
  held click opens the menu. Unload works on any loaded weapon in the four lists, the
  trader's included: the rounds go into the same inventory the weapon is in.

### Fixed

- **The first player of a session gets the world
  ([issue #32](https://github.com/gusmarcum/fallout2-coop/issues/32)).** v1.4.1 froze the
  world until a player had logged in, and the frozen server also stopped sending the
  world to a game that was joining, which a game needs before it can log in. The game
  that asks whether a name is known used up the one copy that was sent. Everyone who
  joined an empty server got a black screen. A frozen server now sends the world to a
  game that joins.
- **Leaving on your own turn does not cost you the round
  ([issue #16](https://github.com/gusmarcum/fallout2-coop/issues/16), follow-up).** The
  moment the server noticed the last player had gone it still ran one live step, which
  ended that player's turn. It freezes on that step now, and a player who comes back is
  told the turn is theirs again.
- **The hit point counter waits for the blow
  ([issue #44](https://github.com/gusmarcum/fallout2-coop/issues/44)).** The counter
  dropped to where it would be after the whole enemy phase while the first attack was
  still being shown. It now comes down blow by blow, with each "You were hit" line.
- **Armor taken off leaves you in your own body
  ([issue #28](https://github.com/gusmarcum/fallout2-coop/issues/28)).** A second player
  who took their armor off was drawn in the host's body (a man in a woman's, or the
  other way round) until they put armor on again.
- **The figure in the inventory shows what you are wearing
  ([issue #28](https://github.com/gusmarcum/fallout2-coop/issues/28)).** It was one change
  behind: bare after putting armor on, armored after taking it off.
- **Dropping what you wear or hold drops it.** Dropping the armor you had on, or the item
  in your hand, straight from its slot did not drop it, and the armor stopped protecting
  you while still worn. Found while testing the report above.
- **Night stays night on a new map
  ([issue #37](https://github.com/gusmarcum/fallout2-coop/issues/37)).** A map entered at
  night was drawn in full daylight until dawn, and so was the world of a player who
  joined at night.
- **Bess lies down until her leg is set
  ([issue #42](https://github.com/gusmarcum/fallout2-coop/issues/42)).** A critter that a
  script lays down with an animation (Bess in Modoc) stayed on its feet for everyone.
- **Enemy item use and script gestures are shown
  ([issue #40](https://github.com/gusmarcum/fallout2-coop/issues/40)).** An enemy taking a
  stimpak or a chem, reloading, or putting a dry weapon away raises its hands again, and
  the Den's orphans are seen making their move on your pocket.
- **A killed enemy bleeds
  ([issue #39](https://github.com/gusmarcum/fallout2-coop/issues/39)).** Two ways to get a
  body with no blood under it. A kill on an enemy that was already knocked down was shown
  with no blood, and the server left its corpse standing for anyone who joined later (it
  also gets up with the right animation now if it lives). And an enemy killed while its
  own last attack was still being shown on your screen was given its corpse too early,
  then played the attack and the death over it, which left the body without its blood
  pool and drawn like a standing figure.
- **An opened door is open.** A door that had slid open still counted as closed in each
  player's own copy of the map for as long as anyone on the map kept walking: the
  movement cursor showed the red X on the tiles behind it. And a door used twice in quick
  succession (a double click) could be left open on screen and shut on the server. Found
  by the release checks, in v1.4.1 as well.
- **Grisham's wild dogs go for the herd
  ([issue #43](https://github.com/gusmarcum/fallout2-coop/issues/43)).** They stood at the
  top of the pasture. The server told every script that nothing was ever walking, and
  scripts that close in on a target a step at a time took that for "the move was
  refused". Scripts are now told the truth about walks.
- **Everyone arrives together when another player triggers a map change
  ([issue #20](https://github.com/gusmarcum/fallout2-coop/issues/20)).** When a player
  other than the host caused it (a dialog that loads a map), the host kept the tile
  number it had on the old map and could land far from the party.
- **No crouch at a weapon the walk did not reach
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13), follow-up).** An
  enemy whose walk to a dropped weapon ran out of action points still crouched and
  grabbed at the ground from where it stopped. The walk is shown and nothing after it.
- **A body lists what the critter had when it died
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13), follow-up).** A
  corpse still listed a spear its owner had thrown or a stimpak it had used, and taking
  it answered "That item is gone."
- **The hand slot goes back to the shot after a reload
  ([issue #33](https://github.com/gusmarcum/fallout2-coop/issues/33)).** It stayed on
  Reload, so the next click reloaded a full weapon.
- **Ammo dragged onto a weapon loads it
  ([issue #34](https://github.com/gusmarcum/fallout2-coop/issues/34)).** In the inventory,
  onto a weapon in the list or in a hand slot.

Not changed: [issue #45](https://github.com/gusmarcum/fallout2-coop/issues/45) (the rocks
under Modoc's outhouse) works as in the original on v1.4.0, v1.4.1 and this version: arm
the charge beside the rocks, leave the cave, and they are gone when you come back.
[Issue #46](https://github.com/gusmarcum/fallout2-coop/issues/46) (an armor reward goes
to every player) is the co-op rule for armor a script hands out, not a fault in that
quest.

## v1.4.1 (2026-10-01)

Fixes for the follow-ups on three v1.4.0 reports and eight new player reports. Three of
them change behaviour you will notice (see Changed). Saves from every earlier version load
unchanged.

### Changed

- **A fight closing the character sheet is a Cancel
  ([issue #12](https://github.com/gusmarcum/fallout2-coop/issues/12), follow-up).** In
  v1.4.0 a sheet the game closed itself (a fight starting under it, a map change) kept what
  the visit had spent. It now takes it back, as Cancel does: Done is the only way to keep
  changes. Quitting the game with the sheet open still keeps what was spent.
- **A line printed by one player's action shows who did it
  ([issue #25](https://github.com/gusmarcum/fallout2-coop/issues/25)).** "You failed to
  pick the lock" from a door's script, "That door is locked" from the game, and the like
  used to reach every player as their own. The player who acted still reads the line as
  written; everyone else reads it under that player's name, "Player2: You failed to pick
  the lock."
- **The world waits for a player to log in
  ([issue #16](https://github.com/gusmarcum/fallout2-coop/issues/16)).** A server with
  nobody playing froze its world only while nobody was connected, and a game that had
  connected but not yet logged in (the account query, the creation screen, the load) set it
  running with every character unattended. A player who had left next to hostiles came back
  to find the fight had gone on without them. The world now stays frozen until a player has
  logged in, and then that player's turn waits for them as it always did.

### Fixed

- **The pipboy's Hit Points line follows a rest
  ([issue #10](https://github.com/gusmarcum/fallout2-coop/issues/10), follow-up).** The
  line above the rest options only redrew when an option was clicked, so a heal showed one
  rest late. It redraws whenever your hit points change while the pipboy is open.
- **No more crouching at a weapon out of reach
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13), follow-up).** When an
  enemy's walk toward a weapon on the ground used up its action points, its AI kept asking
  to pick the weapon up, and each ask played the crouch for everyone while nothing was
  taken. As in the original game, an ask with no points left now does nothing at all.
- **A weapon an enemy picks up in a fight is seen, and stays in its body
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13), follow-up).** Each
  game's copy of an enemy's inventory only updated items it already knew about, so a spear
  picked up mid-fight never reached it: the enemy looked bare-handed while using the spear,
  and its body had no spear to loot although the server had it there. The copy now takes
  in new items.
- **The level-up sound plays for your own level
  ([issue #21](https://github.com/gusmarcum/fallout2-coop/issues/21)).** The server played
  it for the host's levels only, as a broadcast, so the host's level-ups sounded on every
  screen and nobody else's ever did. Each game now plays it when its own level rises.
- **Dialog options open with one bullet for observers
  ([issue #23](https://github.com/gusmarcum/fallout2-coop/issues/23)).** Observers' games
  added a second bullet in front of the one the server already sends.
- **No "Music could not be restarted" line on joining
  ([issue #18](https://github.com/gusmarcum/fallout2-coop/issues/18)).** The music restarts
  by itself a few seconds later; the line pointed at a debug.log the release does not write.
- **Combat Control offers "Use your best weapon" and "Wear your best armor"
  ([issue #22](https://github.com/gusmarcum/fallout2-coop/issues/22)).** The text version
  of the Combat Control menu lacked the two buttons of the original window. They do what
  the buttons did.
- **Observers can scroll a trade
  ([issue #26](https://github.com/gusmarcum/fallout2-coop/issues/26)).** The scroll buttons
  were switched off for everyone but the trading player. Each observer scrolls their own
  copy of the four lists.
- **Another player's worn armor and held weapons stay out of the item list
  ([issue #27](https://github.com/gusmarcum/fallout2-coop/issues/27)).** During a steal,
  every game rebuilds its copy of the thief's inventory from scratch each time an item
  moves, and the rebuild forgot which items were worn or held, so afterwards that player's
  equipped gear showed as loose items on everyone else's screen, in that steal and in any
  trade after it.

Not in this release: [issue #20](https://github.com/gusmarcum/fallout2-coop/issues/20)
(a player or companion arriving far from the party on some maps) could not be reproduced;
see `bugs/054` for what was found.

## v1.4.0 (2026-09-30)

Fixes for eleven player reports. One of them changes how the character sheet behaves: Esc
and C now cancel, as they do in the original game (see Changed). Saves from every earlier
version load unchanged.

### Changed

- **Cancel on the character sheet takes back what the visit spent
  ([issue #12](https://github.com/gusmarcum/fallout2-coop/issues/12)).** Every skill point
  and perk goes to the server the moment it is clicked, so Cancel had nothing left to undo
  and kept everything. The server now remembers what was spent since the sheet opened, and
  Cancel walks it back: skill points, perks (the pick comes back to be made again), Tag!'s
  fourth skill, Mutate!'s trait, Educated's points and Lifegiver's hit points. Done keeps
  everything. As in the original game, **Esc and C are Cancel too: to keep what you spent,
  close the sheet with Done.** Here and Now cannot be taken back, since it pays out a whole
  level, and the game says so. A sheet the game closes itself (a fight starting, a map
  change) keeps what was spent.

### Fixed

- **Screens opened during a fight stay open
  ([issue #11](https://github.com/gusmarcum/fallout2-coop/issues/11), and the follow-up on
  [issue #3](https://github.com/gusmarcum/fallout2-coop/issues/3)).** The character sheet,
  Options and the skilldex closed a couple of frames after they opened in combat: the rule
  that a fight closes open screens was checked on every frame of the fight, not when it
  starts. A fight that starts while one of them is open still closes it.
- **A created character keeps the sex and age picked on the creation screen
  ([issue #14](https://github.com/gusmarcum/fallout2-coop/issues/14)).** The creation
  screen never sent them, so every character arrived male and 25. A female character now
  arrives female, in the female body. The joining player's client and the server both need
  this version for it; an older client still joins as before.
- **An enemy only picks up a weapon it has walked to
  ([issue #13](https://github.com/gusmarcum/fallout2-coop/issues/13)).** An unarmed enemy
  took a thrown spear from twenty hexes away, before it had taken a step: the server handed
  it the item as soon as the pickup was queued. It now walks first and takes the item only
  if it arrives; if it cannot get there this turn, it keeps walking on its next one, as in
  the original game.
- **The Temple of Trials says what it paid
  ([issue #6](https://github.com/gusmarcum/fallout2-coop/issues/6)).** Lines a map prints as
  the party arrives, such as Arroyo's "You passed the trials of Arroyo." and the experience
  line, were dropped with everything else the server holds back while it loads a map. They
  now reach every player once the map has loaded.
- **Only the player who arms a charge reads "You set the timer"
  ([issue #5](https://github.com/gusmarcum/fallout2-coop/issues/5)).** The others read
  "\<name> sets the timer." instead.
- **Healing in the inventory shows at once
  ([issue #9](https://github.com/gusmarcum/fallout2-coop/issues/9)).** The hit point
  counter and the inventory's own hit point line only changed once the inventory closed.
  Both now count while it is open.
- **Resting shows and heals
  ([issue #10](https://github.com/gusmarcum/fallout2-coop/issues/10)).** The hit point
  counter and the pipboy's date and clock now update while the pipboy is open. Rest heals
  once for every 180 minutes, counted in rounded-down steps, so a single three hour rest
  counts 169. The original game carries that count over to the next rest; the server
  started it again for every rest, so rests of three hours or less never healed. The count
  now carries over, and from the second three hour rest on, resting heals.
- **Swapping between empty hands is instant
  ([issue #7](https://github.com/gusmarcum/fallout2-coop/issues/7)).** Punch to kick
  waited a second for an animation that never plays. The wait now only happens when a
  weapon is drawn or put away.
- **The idle head scratch no longer blocks input
  ([issue #15](https://github.com/gusmarcum/fallout2-coop/issues/15)).** It counted as an
  action, so the wait cursor showed and clicks were ignored until it finished. A click now
  cancels it, as in the original game.

### Added

- **Proofs for these fixes.** [`tools/issue_wire_proof.py`](tools/issue_wire_proof.py)
  checks the server side of issues 5, 6, 10, 12, 13 and 14 with scripted players, and
  [`tools/client_screen_proof.py`](tools/client_screen_proof.py) gains checks for issues 3,
  7, 9, 10, 11, 12, 14 and 15 that run the real game client with a recorded keyboard. Each
  can show its defect on an older build.

## v1.3.2 (2026-09-28)

Three fixes, all from player reports. The first one matters to every world: maps the party
had already visited went back to new. Saves from every earlier version load unchanged.

### Fixed

- **Visited maps stay visited
  ([issue #4](https://github.com/gusmarcum/fallout2-coop/issues/4)).** The dead stood up
  again, emptied chests were full, and people greeted the party as strangers, on every map
  except the one the party was standing on; after a server restart a save seemed to keep
  only the area it was made in. The state of each visited map is a file in the world
  folder, and the game client erased those files every time it started, as the original
  game does before its main menu. The host plays from the world folder, so each time the
  host joined, the running world lost its record of every earlier map. A client started to
  join a server now leaves those files alone. The server also keeps its own copy of each
  one and puts back any that go missing, and says so on its console, which covers an older
  client or the original game started in that folder. A map that was lost before this
  update loads as new one more time, then stays the way the party leaves it. Quests,
  experience, karma, the characters and the world map were never affected.
- **A player who joins sees their own hit points
  ([issue #2](https://github.com/gusmarcum/fallout2-coop/issues/2)).** The counter of a
  joining player showed the host's hit points until that player was next hurt or healed, or
  the party changed map. The server had the right number throughout; only the screen was
  wrong.
- **Chat works during a fight
  ([issue #3](https://github.com/gusmarcum/fallout2-coop/issues/3)).** `T` opened the chat
  box in combat and the next frame closed it, and the Enter meant for the message asked to
  end combat instead. The box now stays until the line is sent (Enter) or cancelled (Esc).
  While it is open it takes every key, so the End Turn and End Combat buttons type into it:
  send or cancel first.

### Added

- **Proofs that use the real game client.**
  [`tools/map_state_proof.py`](tools/map_state_proof.py) kills two critters, leaves the
  map, starts a real game client in the server's folder, walks back, saves, restarts and
  walks back again, and checks the world at each step.
  [`tools/client_screen_proof.py`](tools/client_screen_proof.py) checks the hit point
  counter and the chat box the same way, from the client's own screenshots and a recorded
  keyboard. Both need Python and a sandbox copy of a game folder.

## v1.3.1 (2026-09-27)

One change to how the game is played together, asked for in
[issue #1](https://github.com/gusmarcum/fallout2-coop/issues/1): experience is shared. An
award used to go to whoever earned it, so the player who landed the last hit or finished
the quest levelled and the player next to them did not. Every award now pays every
connected player in full. Saves from every earlier version load unchanged.

### Added

- **The party levels together.** Every experience award pays every connected player, in
  full and exactly once, the earner included: quest and dialogue rewards, kills (a fight's
  kills are one purse, paid when the fight ends), skill use, stealing, and spotting an
  encounter on the world map. Nothing is split, so two players level at the pace one
  player would alone. Each share goes through that player's own sheet, so Swift Learner,
  level-ups, skill points and perk picks stay individual. A player who is down is paid
  with the rest as long as one teammate is standing; a player who is not connected is not
  paid. The perk Here and Now still levels only the character who takes it.
  `F2_PARTY_XP=0` on the server returns to individual awards.
- **Every award on the server console.** One line per award names its source, who earned
  it and what each player was paid, for example
  `[xp] kills 150 by the party -> Host +150 (xp 207082, level 20), Friend +150 (xp 98435, level 14)`.
- **Operator verbs.** `partyxp <slot> <amount>` pays an award the way play does.
  `xp <slot> <amount>` still pays one seat only, which makes it the way to close a gap
  between two characters that already exists. `spawn <pid> [n] near` places a critter on
  the first free hex beside the host.
- **A way to test co-op alone.** One PC runs one game client, so one person cannot fill a
  second seat with a real game. [`tools/solo_test`](tools/solo_test) fills it with a
  script that stays connected as the second character, hands its combat turns straight
  back, and reports what that player's screen is sent and what every award paid. It needs
  Python and a save with two characters.

### Changed

- **A level-up does not heal a player who is down.** They keep the higher maximum, and the
  revive sets their hit points as before.
- **`spawn` is documented as it behaves.** The README said tile `-1` places the critter
  beside the host. It places it at a random reachable spot within 30 hexes of a player;
  `near` is the placement the old text promised.

## v1.3.0 (2026-09-11)

Ten fixes, every one of them from live play. Three could end a session on the spot: a
vanilla script line that killed the server, a status message that killed the client, and a
solo world that forgot which character was yours. The rest came out of one long afternoon
in Navarro and San Francisco: elevator panels going quiet, screens closing the moment they
opened, a car that vanished on load, and planted explosives going off in the wrong place.
Saves from every earlier version load unchanged.

### Added

- **Launchers in the zip (re-issued 2026-09-27).** `start-server.cmd` lists the world's saves
  and continues the newest co-op save on Enter, or starts a new game the first time;
  `join.cmd` asks for a character name and the host's address once and remembers them. Both
  live in `dist/windows`. The exes are unchanged.
- **Two diagnostics for operators.** `F2_TRACE_PARTY=1` prints one roster line per party
  member every 25 seconds (script id, tile, elevation, distance to the leader), which tells
  a member with no script apart from a slow follow loop. Every detonation now prints two
  console lines naming the charge, who was holding it, the tile it went off on, the damage
  range, and the critter at the center.

### Fixed

- **A trade started from a dialogue line opens the trade screen.** Picking the option that
  begins bartering sent the dialogue page first and the trade second, so the player was left
  looking at an empty page. A pending trade is served before the page now.
- **No stray red box during a trade.** Objects that had no place on the map yet were drawn
  as a red question mark in the corner of the screen. Unplaced objects are skipped.
- **Installing the part in the Gecko power plant no longer takes the server down.** Festus's
  script calls a window opcode through an Interplay typo (`display` where `display_msg` was
  meant), and the server's stub for that opcode aborted the process. The window opcodes
  answer headless and draw nothing now. A bytecode walk of all 1,443 shipped scripts
  confirms Festus is the only reachable caller.
- **The controls-released notice no longer crashes the client.** A scripted scene that holds
  the interface for more than 15 seconds trips the input-lock watchdog, and the watchdog's
  message was a constant that the display monitor word-wrapped in place. The monitor wraps a
  copy now. The Vic and Valerie reunion in Vault City was an endless crash loop before this.
- **A solo world keeps your character and your name.** A world with one player never wrote
  the block that records which account owns which body, so every restart reopened character
  creation, and finishing it applied a fresh roll to the campaign character: level 1, no XP,
  no perks. Solo saves carry the account table now, a body with a level or any XP refuses a
  creation roll outright, and the greetings say what actually happened.
- **Companions keep up.** The server pumps the background script tick once per beat where
  vanilla pumps it every frame, so on a busy map a companion re-checked its follow about
  every four seconds and kept stopping where its leader used to be. Party members now get
  their own follow heartbeat twice a second, under the same dialog, combat and movie gates.
- **An elevator panel keeps working after you pick the floor you are already on.** That
  answer skips the panel's gauge animation, so it reached the server while the animation
  that opened the panel still counted the player as busy, and the busy gate threw it away
  without releasing the pending offer. The panel then stayed silent for the rest of the
  session. The answer is never dropped now, and every answer ends the offer.
- **Screens stop closing the moment they open after an elevator ride.** The elevator panel
  turned scripts back on when it closed, which on a client means it runs NPC scripts the
  server already runs. An NPC asking to start a conversation then left the client in a state
  where the inventory, loot and other screens close on their first frame until it restarted.
  The panel restores the state it found, and a client ignores local conversation requests.
- **The car survives a cancelled world map trip.** Driving off clears the marker that says
  where the car is parked, and arriving somewhere sets it again. Backing out of the world
  map with Escape never did, so a save made after that lost the car on load: the car's own
  script deletes it when the marker is not its tile, and the town script that would put it
  back does nothing while a save is loading. A cancelled trip re-points the marker at the
  car standing on the map.
- **A planted or dropped charge goes off where it actually is.** A save records each bomb
  timer against its object id, and object ids are only unique within one map, so after a load
  the timer could attach to a piece of local scenery that shares the id: the blast landed on
  that scenery for no damage, destroyed it, and the real charge sat inert in the victim's
  pocket. The loader now prefers the object that actually carries a timer.

## v1.2.0 (2026-09-10)

Cutscenes come back, and a few things the game only shows two players. Most of this came
out of one long night of proving what the server actually does with a save, which is how
three save bugs older than any of our releases turned up. Saves from every earlier version
load unchanged.

One thing to know: a save made before the account system (before player names) asks for a
character once on the first join, and applies the roll to the host body. To keep that old
character, join once with the `F2_PLAYER_CREATE=ask` line removed from the join file.

### Added

- **One suit per player.** The game places exactly one Advanced Power Armor in Navarro and
  one Mk II in the oil rig's trap room. The first time the server loads one of those maps
  it tops the locker up to one suit per seat in the save, so a second player is not sent
  through Navarro without a disguise because the first one took the only suit. Nothing is
  removed, a revisit changes nothing, and the rule table in `src/server_seat_items.cc` is
  the place to add more.

### Changed

- **Cutscenes always play.** `F2_MOVIES=0` used to switch scripted movies off on the
  server, and the launch files this project shipped set it, so no cutscene ever reached
  the players: not the tanker leaving for the oil rig, not the rig going up. The switch
  was adopted for a client that crashed on the Temple of Trials cutscene, and that crash
  was the client's own mods, not the movie. The switch is retired; a launch file that
  still sets it gets one notice at boot and is otherwise ignored. Clients must run
  unmodified game data.
- **A cutscene can no longer park the server.** The movie barrier releases on the first
  player to finish or skip, as before, and now also on its own after three minutes if no
  player ever reports back, with a line on the console. The operator can release it by
  typing `movdone` on the command channel.

### Fixed

- **A server started on a fresh map can save.** The slot writer copies the automap
  database into the slot and gave up when the file did not exist. Only a client creates
  that file, so a dedicated server hosting a new world from its own folder failed every
  save with "error 0" until a client happened to run beside it. The server now writes
  the same empty database the client would have.
- **A new world starts from the shipped maps.** Starting the server on a fresh map in a
  folder that had hosted another world kept that world's map state files, and the loader
  prefers those, so places the old world had visited came up already looted and cleared.
  The server now clears them, like the game's own new game does.
- **A failed save no longer damages the slot.** The save backup covered the save file,
  the maps and the automap but not the companion protos, which are written before the
  step that can fail. A failed save restored everything else and left protos from the
  world that failed to save, and loading that slot crashed the game. The protos are now
  backed up and restored with the rest, and a recycled autosave slot is emptied of them
  too. `F2_SERVER_DEBUG_LOG=1` makes the server name the failing step in
  `f2_server-debug.log`.
- **The character creation screen opens once, not on every launch.** With
  `F2_PLAYER_CREATE=ask` the client opened the creation screen before connecting, because
  it could not know whether the server already had the name, and the server then threw the
  roll away for a returning player. The client now asks the server first and opens the
  screen only for a name the world does not know. A fresh world still asks everyone once.
- **Leaving the worldmap no longer flashes the map you just left.** Picking a destination
  (or being pulled into an encounter) closed the worldmap screen a second or two before
  the new map arrived, and in that gap you were shown the map you had left, with whatever
  its fight still had queued playing at full speed. The screen now holds on black until
  the new map is applied, the way the original game loads the new map underneath the
  worldmap. Escaping the worldmap still returns you to the old map at once.
- **The world trace no longer reports a correct saved-state load as a reset.** With
  `F2_TRACE_WORLD=1`, re-entering a visited map logged "fresh .MAP (no saved state)" for
  the inner load of the saved file, which made every revisit read like the very bug the
  line exists to expose. It now says "loading the saved state file".

## v1.1.0 (2026-09-08)

A bug-fix release with three changes you will notice. Everything here came out of one
long play session on the oil rig.

### Fixed

- **The Navarro minefield no longer takes your controls away.** Stepping on a mine left
  the player unable to open a menu, pan the screen or use the mouse, with clicks only
  half registering, until they restarted the game. The mine's script disables the
  interface and never re-enables it; in the original game the explosion's own code hands
  the controls back, because the flag is shared between the scripts and the engine on one
  machine. Co-op had split that flag across the wire and only reconnected the script half,
  so the release never reached the player. Six of the game's scripts leak a lock this way,
  including two in Modoc and one in New Reno, and this fixes all of them. The client also
  now releases any input lock held longer than fifteen seconds and says so, so no script
  can cost a session again.
- **A save made after Frank Horrigan dies is playable.** Loading one booted the world,
  served a single beat and kicked everybody out, which looked exactly like the client
  crashing on that map. The oil rig's entry script signals the game's ending on every
  entry once Horrigan is dead, and the serve loop honoured it. A keepalive server now
  logs that once and keeps running; stopping it on purpose is still `quit` on the command
  channel.
- **The nine-door puzzle in the Enclave works.** One of the terminals opens two doors and
  then closes those same two a few lines later. The original game's doors slide on a
  deferred animation, so the second instruction quietly does nothing and the doors stay
  open; the server applies the slide immediately, so it undid the first instruction and
  that terminal could never open anything. The doors also appeared open on screen while
  the server still blocked the way through them.
- **Power armour cannot be taken off twice.** Rarely, a suit's bonuses were removed twice
  over, dropping Advanced Power Armor's wearer from 9 Strength to 1 rather than 5, and it
  stuck. Armour class and every damage resistance were being double-subtracted the same
  way, unnoticed. The bonuses can now only be taken off the body they are actually on.

### Changed

- **Autosaves rotate through their five slots in order** — 11, 12, 13, 14, 15, then back
  to 11 — instead of always recycling whichever save was furthest behind in in-game time.
  The old rule kept the most-progressed saves longest, which sounds right and degenerates:
  load an earlier save and play on, and every autosave lands on the same slot forever. The
  trade is real and worth stating: after going back to an older save, the rotation will
  overwrite the newer, further-along ones within one lap. Manual slots are where a save
  worth keeping belongs.
- **The ending no longer asks whether you want to keep playing.** In a shared world the
  answer is always yes, and one player's dialog box would sit on their screen while
  everyone else played on. The slides and the credits still play in full first. Single
  player still asks.

## v1.0.0 (2026-09-07)

**Fallout 2 has been played from start to finish in co-op.** That is what the version
number is for. It is not a claim that nothing is left to fix; it means two people can
begin at the Temple of Trials, play the whole game together, and beat Frank Horrigan,
which is the bar this project was built to clear.

### New

- **The server owns the ending.** Winning already showed the slides, because a viewer
  runs map scripts locally and each client played the sequence off its own script
  execution. That worked, and play continued afterwards, but nothing coordinated it: the
  dedicated server drops the request, so it depended on each client happening to run a
  script the server had discarded. It is a wire event now, announced by the server, with
  the slides still chosen from the globals that world earned. No reload and no shutdown
  follows, and the closing "keep playing?" prompt cannot quit anyone out of a live
  session.
- **`ending`** on the operator console replays it on demand.
- **`stat <slot> [stat] [value]`** reads or repairs a seat's base SPECIAL. It prints base
  and current side by side, so an armour or drug bonus shows as the difference. Nothing
  could reach the seven base stats before, which made repairing a character a SAVE.DAT
  edit with the server down.

### Fixed

- **NCR shot the second player for a weapon he had already put away.** Holstering in
  vanilla means switching to your empty hand, not dropping anything, and a script reads
  the hand you are holding up. On a dedicated server the opcode asked a stub pinned to
  the left hand, so swapping was invisible, and the filter was applied only to the
  anchored player, so everyone else reported both hands unconditionally. The second
  player could never comply. Now every script-facing hand reader resolves the real
  active hand, for every player.
- **A client closed itself on the oil rig, instantly, every load.** Post-Horrigan the
  map's entry script signals the end of the game, and a viewer runs map scripts locally
  while loading a map to render it. The dedicated server was guarded against that; the
  client never was, so it set the terminal quit and exited. The map appeared for a
  fraction of a second and the window shut, with no crash dump because it was a clean
  exit. A viewer never self-quits from a script now.
- **Winning the game shut the server down.** `op_endgame_movie` bypasses the script
  request queue and calls straight into the headless branch that sets the terminal quit,
  so the world would have stopped mid-ending, moments after the players started watching.
- **A silent server death now names itself.** The terminal quit ended the serve loop with
  no log line, indistinguishable from a clean shutdown, so the clients being dropped a
  second later looked like the broken half. All five sources report themselves and the
  loop prints the tick it saw one on.

## v0.6.0 (2026-09-06)

### New

- **Trading between players.** Talk to another player to propose a trade; on yes both open
  the vanilla trade screen with each other while the world keeps running. Offer locks a
  table, two locked tables raise an accept box on both sides, two yeses swap. Stealing from
  a player is refused.
- **Death is a team matter.** No self-revive. A teammate revives a dead player by using the
  body, a healing item, First Aid or Doctor: free out of combat, 4 AP on their turn in a
  fight. A revived player gets their turns back. When nobody is left standing every client
  plays the death screen and the server reloads the most recently written save.
- **Quicksave and quickload.** `F6` writes server slot 16, `F7` reloads it in place for
  everyone, in combat and while dead. Admin `load <n>` works while a world runs.
- **Combat orders presets.** The companion orders menu has a Disposition line that cycles
  Custom, Coward, Defensive, Aggressive and Berserk.
- **Companions step aside** when they are the only thing blocking a walk or an approach,
  and the walk is retried.
- **Console**: `kill <slot>`, `spawn` takes a scripts.lst number so the NPC talks,
  `despawnall`; the server window reports a client that stops draining its stream.
- **Viewer `audit`** dumps the windows, the floating objects and every player-art critter
  into `debug.log`.

### Fixed

- Sliding doors and elevator doors drifted upward with every open-and-close cycle and the
  drift was saved; frames now step with the animation's art offsets and every door is put
  back in place at map load (bugs/010).
- Elevators asked for the floor twice (bugs/009). `Esc` on the panel cancels the ride.
- The San Francisco Brotherhood door opened and closed in the same beat (bugs/011).
- Power armor's +3 Strength and radiation resistance applied only to the host (bugs/012).
- A player being stolen from saw their worn gear vanish from their own screen (bugs/013).
- The action-point bar could open a turn showing last turn's leftover (bugs/014).
- An offline teammate's parked body was drawn at the top-left corner of the screen.
- A player's sprite followed whichever hand held a weapon instead of the active hand.
- Crash on death: two new messages were string literals the message log writes into.
- The death screen garbled the rest of a large screen.
- Music stayed silent after a change between two maps that share a track.
- Two client heap-corruption crashes: merged inventory stacks freed twice. Wire stacks are
  mirrored as their own slots, the engine reports every free to the mirror, and a live-object
  registry turns a stale pointer into a logged skip.
- The whole world froze while any client loaded a map: server sends were blocking. Sends
  are non-blocking with a per-client queue (20 s freeze before, 0.2 s after).
- Companions were lost on the first map change after a load; `party` and `partyadd <pid>`
  repair worlds already hit.
- Out-of-combat input could stay blocked behind a stuck animation; capped at 3 s and logged.
- The inventory screen logs why it closed, for the "I does nothing" report.
- `tools/repair_vault_city_gate.py` removes the stacked blocking hex that walls off the
  Vault City gate in an affected save (bugs/008).

### Under the hood

- CI builds the two shipped binaries with MSYS2 mingw-w64 and the shipping flags, plus a
  Linux x64 build and cppcheck; the dead phone, Mac and 32-bit matrix is gone.
- Sandbox proof scripts under `tools/`: trade and death (51 checks), quicksave (26), armor
  perks, the parked body (14), inventory.
- Bug notes 008 to 014 under `bugs/`.

### Upgrading from v0.5.0

- Update the server and every client together: the wire gained events and verbs.
- Saves carry over. Slot 16 is now reserved for the quicksave.
- `R` no longer revives you; a teammate does.
- Power armor worn before the update: take it off and put it back on once.
- Doors that drifted in an existing save are put back in place on the first load.

## v0.5.0 (2026-09-04)

First release as its own project.

- Reconnecting keeps the world: the whole worldmap city table and quest-variable table ride
  every join; dead players stay down.
- Terminals and computers open their conversations; the conversation is attributed to the
  player who clicked.
- Companions follow whoever recruited them.
- Companion combat orders as a dialogue menu served by the server.
- A failed audio device is detected and reported; music that dies is restarted by a watchdog.
- Dialogue: no stale options over new ones, long replies page, the Review button works,
  chat on `T` also in combat.
- Two-handed weapons use one slot; arming one explosive arms one; TAB opens the automap;
  Push works on companions; a stuck wait cursor clears itself; operator `save` refuses
  when it would fail; `gvar` console command.
- Windows test harness: the 41 golden scenarios run headless and deterministic on Windows.

## v0.4

The base: [Cahb/fallout2-ce-coop](https://github.com/Cahb/fallout2-ce-coop) v0.4.
