# 107: Chat is lost under fights and conversations

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players and the real client;
not yet confirmed in live play.
**Files**: `src/client_say.cc`, `src/input.cc` (`inputSetKeyCapture`), `src/server_main.cc`,
`src/presenter_network.cc` (`flushNow`), `src/main.cc`, `src/display_monitor.cc`,
`tools/issue_wire_proof.py` (`talkchat`), `tools/client_screen_proof.py` (`saybox`,
`chatfight`, `talksay`).

## Symptom
A fight starting closed the chat box and the rest of the word went to the game as hotkeys.
Nobody could type under a conversation, and lines said then arrived afterwards. A long draft
vanished.

## Root cause
The box was cancelled on entering combat and only the main loop read its keys. The server's
waiting loops never flushed what was queued. `windowDrawText` draws nothing when text is too
wide.

## Fix
The box takes keyboard keys before any screen, through the key capture hook, and stays open
into a fight unless it was empty and idle. The waiting loops call `flushNow`. Heard lines are
drawn at the top while a screen covers the log. A long draft shows its end, and very long
words are broken in the log.

## Note
A new server barrier loop needs `sendWhileWaiting`.
