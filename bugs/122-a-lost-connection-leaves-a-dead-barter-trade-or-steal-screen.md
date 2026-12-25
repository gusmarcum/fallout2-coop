# 122: A lost connection leaves a dead barter, trade or steal screen

**Status**: Fixed in 2.0.2, covered by check `lostbarter`.
**Files**: `src/client_net.cc` (`viewerServiceTicker`), `tools/client_screen_proof.py`
(`lostbarter`).

## Symptom
The server stopped during a barter, a trade between players or while stealing. The screen stayed,
Esc and Enter did nothing, and the game had to be killed.

## Root cause
The same as in note 113. These three screens end when the server says so, and Esc only asks it.

## Fix
When the pump fails, `clientBarterOnEnd` and `clientStealOnEnd` are called as if the server had
ended them. The check covers a barter that is watched and a trade.
