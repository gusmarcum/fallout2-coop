# 109: The indicator boxes of scripts never show

**Status**: FIXED (2026-12-25), proven on a sandbox with the real client; not yet confirmed in
live play.
**Files**: `src/server_stubs.cc` (`interfaceTagShow`, `interfaceTagHide`),
`src/coop_data.h` (`gCoopIfaceTags`), `src/server_loop.cc` (`ifaceTagsEmit`),
`src/client_net.cc` (`applyIfaceTags`), `src/sfall_opcodes.cc`,
`tools/client_screen_proof.py` (`rpuboxes`).

## Symptom
The Restoration Project's "crippled" box never appeared, for any player.

## Root cause
The server's tag functions were stubs that returned false. The mod's global script also
looks for `dude_obj` in the party member list, which holds the host's body even while the
script takes another player's turn.

## Fix
The server keeps one word of tag bits per player slot, set for whoever the script is running
for, and sends the words with each baseline and on change. Each client draws its own slot's
boxes above tag 4, the game's own being left alone. In a global script, `party_member_list`
shows the current player in the host's place.

## Note
The operator verb `cripple <slot> <bits>` exists for this test. `interfaceTagSetText` was not
changed here.
