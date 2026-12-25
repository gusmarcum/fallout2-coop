# 093: A named character can be taken, and the command port is open

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_control.cc` (`serverControlLine`, `serverControlBeginDrain`),
`src/server_net.cc` (`CommandListener::listen`), `dist/windows/start-server.cmd`,
`compose.yaml`, `tools/issue_wire_proof.py` (`claimowned`, `pendinglogin`, `cmdlocal`).

## Symptom
A client started without a name could `claim` a character that belongs to a named player. A
new player who joined during a fight, gave up and joined again was left watching. The
operator's command port answered from the network.

## Root cause
`claim` only asked whether the slot was free. A queued login stayed queued after its
connection closed and blocked the next try under the same name. The command port listened
on every address and has no password.

## Fix
A slot that an account owns is for `login` alone. A queued login is dropped with its
connection, and a newer one under the same name replaces it. The command port listens on
`127.0.0.1` unless `F2_SERVER_CMD_ADDR` names another address.

## Note
Test tools that drive saves holding accounts set `F2_SERVER_CLAIM_ANY`. The Docker setup sets
the address itself and still publishes the port on the host's own address only.
