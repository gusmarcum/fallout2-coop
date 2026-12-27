# 149: Quiet maps, and people who stand frozen

**Status**: FIXED (2026-12-26), measured with the real client; not yet confirmed in live play.
**Files**: `src/client_net.cc` (`mapNoises`), `src/main.cc` (the puppet levers), `src/animation.cc`
(`_dude_fidget`), `src/client_present.cc` (`clientAnimOnMove`).

## Symptom
1. A map's background noises (wind, dogs, birds, shots; 137 of the 151 maps have some) played once when the
   map loaded and then never again. The original plays one every 15 to 20 seconds.
2. After joining, and after every map change, nobody on the screen moved while standing. Opening and closing
   the inventory or the Pip-Boy brought the idle animations back until the next map.

## Root cause
Both are things the original does on its own in the background, and that neither side did in co-op.
1. The noises repeat from the event queue (`EVENT_TYPE_GSOUND_SFX_EVENT`). A viewer has its scripts off and
   never runs its queue; the server runs its queue but has no sound and never adds the event.
2. The viewer removed the `_dude_fidget` ticker after each world load. Closing any screen that switches the
   world off adds it back (bugs/036 describes this), so it was on or off depending on what you last opened.

## Fix
1. The viewer keeps the time itself, 15 to 20 seconds, and is quiet where the original is: in fights,
   conversations and movies, and on the world map.
2. The ticker stays. Two guards go with it: a critter that is walking is not picked, and a walk ends an idle
   animation, as the original does when it registers the walk. Without the second one a critter that started
   to walk in the middle of an idle animation slid along with still legs.

## Verification
The real client, standing still, camera still, 15 seconds in the oil rig: before, 0 of 37 pictures differ from
the one before and no idle animation starts; after, 19 of 37 differ and 4 idle animations start.
Vault City, about 40 seconds standing still: no noise before, two after.
A second player who takes two steps, stands about two seconds and steps again, for seven minutes in view of
the client: 10 walks started during an idle animation, and each one ended it. The legs move for the whole walk.
`F2_TRACE_EVENTS=1` prints `[fidget]` lines.
