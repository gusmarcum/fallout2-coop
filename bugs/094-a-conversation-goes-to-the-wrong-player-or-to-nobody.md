# 094: A conversation goes to the wrong player, or to nobody

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/script_request_handler_server.cc` (`conversationPlayer`, `dialogNodeComing`),
`src/server_script_rules.cc` (`serverDialogNoteOpener`, `serverDialogTakeOpener`),
`src/server_control.cc` (`serverControlCanAnswer`, `serverControlDialogDriverLost`),
`tools/issue_wire_proof.py` (`talkdriver`).

## Symptom
A conversation an NPC started went to the host across the map, to whoever last used a door,
or to a dead player, and then the game stood still. The same happened when the talker died
or left.

## Root cause
Who may answer was a one-shot note left by the talk and use verbs. It could be stale,
missing, or eaten by a conversation that was already open.

## Fix
One rule: the player whose own action opened it, otherwise the living, connected player
nearest to the speaker, same floor first. That player is `dude_obj` until it closes. Openers
are kept per speaker, so a second request waits with its own name. A conversation whose
player dies or leaves is closed. "Please wait" is only said once a page is really coming.

## Note
With one player nothing changes. A new way of opening a conversation should call
`serverDialogNoteOpener`.
