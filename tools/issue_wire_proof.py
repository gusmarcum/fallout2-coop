"""Headless proofs for the server side of GitHub issues 5, 6, 10, 12 and 14.

Every check here is decided by the server: what it streams (the console lines on the
wire, parsed and checked against their address), what it logs, and what the operator's
`sheet` reply says about a row. The players are fake wire clients that log in by name,
so no game window is needed.

  timer     issue 5. The host arms a charge. "You set the timer." must go to the host
            alone, and the second player must be told "Tester sets the timer." instead.
  templexp  issue 6. The party walks out of the Temple of Trials into Arroyo for the
            first time, where the village's map-enter script pays the Temple XP and
            prints "You gain N experience points", the Temple line and the reputation
            line. Those lines must reach the players (they used to be dropped with the
            rest of what a map prints while it loads).
  rest      issue 10. The host is hurt and rests three hours, twice. The first rest
            counts 169 of the 180 minutes a heal needs (vanilla rounding) and heals
            nothing; the second must heal, because the count now carries over.
  cancel    issue 12. The second player opens the sheet, buys skill points, takes perks
            (Tag! with its follow-up included), and cancels. The row must be back where
            it was, skill values included. A sheet closed with Done keeps its spends.
  create    issue 14. A new player created female and 30 must arrive female and 30, in
            the female body. A creation line from an older client (no sex, no age) must
            still work and give the old male, 25.
  reach     issue 13. In a fight, a spear lies twelve hexes from the host and the host
            goes for it (the same actionPickUp an NPC's weapon hunt calls). One turn's walk
            cannot reach it, so nothing may be taken that turn; the next turn's walk reaches
            it and it is taken.
  retry     issue 13, follow-up. The far attempt, then a second attempt in the same turn
            with no AP left: vanilla abandons it before it starts, so nothing may be
            recorded or shipped (v1.4.0 shipped the crouch from where the host stood).

  joinfreeze  issue 16 (and 32). The host drops out of a fight on its own turn, the server
            sits with nobody in, and a connection comes back and waits before logging in.
            It must be sent the world while it waits, with the sim clock standing still
            and the turn still the host's; the login gets the turn said once more. Then
            the same for a second player who comes back alone.

  sneakrun  issue 29. The host turns Sneak on and walks: it stays on. It runs: the run must
            end it, as vanilla's run click does. With the Silent Running perk the run
            keeps it.

  hostplace  issue 20. Two players stand in Arroyo and the SECOND one asks for a map change
            with no tile named, as a script's load_map does when that player's dialog runs
            it. The host must arrive beside them; it used to keep the tile number it had
            on the old map.

  companions  issues 20 and 41. Two players and a companion that follows the second one.
            Its owner changes floor: it goes with them. The other player changes floor: it
            stays where it stood. With no owner recorded it keeps to whoever is on its
            floor. After a map change it stands beside its owner, and a save and restart
            keeps who it follows.

  dogs      issue 43. The host enters Grisham's brahmin pasture and waits. The wild dogs
            must run down the map to the herd and attack it; they used to stand at the
            top, because the server answered every script's anim_busy with "no".

  rocks     issue 45. The host arms a stick of dynamite beside the rocks under Modoc's
            outhouse, leaves the map (which sets a ticking charge off, as in vanilla) and
            comes back: the quest flag must be set and the rocks gone.

  armoroff  issue 28. The host is a man and the second player a woman. She puts a leather
            armor on and takes it off: she must be back in her own body (she used to
            stand in the host's). She then drops the armor while wearing it, and a spear
            while holding it: both must leave her pack (neither did), and her armor class
            must be back where it started.

  bess      issue 42. The host enters Modoc: Bess the brahmin must be lying on her side
            (her script lays her down with a sequence of animations, which left no trace
            on the server). The host heals her leg: she must get up, and still be up in
            the next snapshot.

  bunload   issue 38, the server's half. The host carries a loaded pistol into a trade
            and asks for it to be unloaded where it lies: the trade's stream must say
            what a weapon is loaded with, and after the unload show the pistol empty and
            its rounds beside it. The same for a loaded weapon in the merchant's stock.

  gestures  issue 40. The host stands beside the Den's orphans until one tries its pocket,
            then fights a raider that was handed a stimpak, an empty pistol and its
            rounds. Both the orphan's move and the raider's raised hands must be sent to
            the players as recorded animations (neither ever was).

  pronekill  issue 39. The host knocks a raider down and the operator kills it where it
            lies. The kill must be shown with the blood animation of a lying critter and
            the corpse given a lying art in its blood (the server recorded no blood for a
            critter killed while down, and left its corpse in its standing art).

  orderspages  issue 22, follow-up. A companion's Combat Control menu had ten lines and
            a conversation window shows eight: "Wear your best armor" and "Done" could
            not be seen. It is two pages now, and each must fit the window.

  healcap   issue 59. Two hurt players, both good at First Aid. The host uses up its
            three for the day; the second player must still have three of its own,
            and a save and a restart must keep its count.

  deadentry  pull request 73. A player who is dead when the party enters a map must
            still be a body on the ground there (it was stood up, dead).

  vaultsuit  pull request 72. The second player asks for the map after the Temple;
            the host must arrive in the vault suit too (it kept its tribal clothes).

  horrigan  issue 48. After day 35 the party sets off across the world map: it must
            be taken to the Horrigan scene's map, and be able to travel on after it
            (the server sat on a world map that took no clicks).

  cartracks  issue 53. The second player walks onto the stolen car's parking spot in
            New Reno and answers the conversation the spot opens: the conversation
            must end and the world run on (the answer was dropped and the server
            waited for ever).

  rotkeys   pull request 65. `rot -1` turns the character the other way, and a bare
            `rot` still turns it clockwise.

  drugdeath  a player who dies while a drug works and is revived has the same stats as before
            once the drug is over, in a fight or by the operator.

  drugtravel  pull request 88. The second player takes Buffout and the party moves to
            another map: the drug must go on working there and wear off in its time (it
            ended for everybody but the host the moment the party left).

  renocar   issue 52. The car parked in Virgin Street must not be in Commercial Row when
            the party walks there, and must still be in Virgin Street afterwards.

  renotheft  the theft that belongs to it: the first car left there is stolen and stands
            in the chop shop.

  caveladder, cavestuck  issue 45. Lighting the charge under Modoc's outhouse and climbing
            out clears the rocks; a player revived after the blast can climb out (run it
            with the Restoration Project's files to see the old fault).

  askexit, exitplain  issue 19. With F2_SERVER_ASK_EXIT=1 the others are asked before a
            step on an exit takes the party along; without it nothing has changed.

  floorlight  issue 37, the rest of it. Two players on two floors of a map: a script that
            sets the light (night outside, lamps in a cellar) sets it for the floor it is
            on, not for everybody.

  chestclose  a container a player opened closes again for everybody, and says so.

  skinning  issue 96. Smiley's lesson goes to the whole party, not to the one who asked
            for it alone.

  templechest  issue 94. The guardian of the Temple of Trials puts every player's things in
            the chest, not only those of the one who talks to him.

  laddie    issue 101. Laddie runs to the well by himself and can be talked to.

  gangwar   issue 102. In New Reno the two families come to the fight they were called to.

  scenelock  issue 48. While a scene plays for the whole party nobody walks off in it.

  reviewpick  issue 97. The players who watch a conversation are told which answer the one
            who talks has given, for the Review window.

  brahminnight  issue 99. The second player takes Grisham's job in Modoc: it is night in
            the pasture for both players.

  twofloors  issue 98. A fight with the party on two floors: everybody on both floors gets
            their turns, and nobody fights somebody on another floor.

  stealalone, stealends, stealcaught  issues 17 and 27. A theft is the thief's own: the
            others see no screen and the world does not stand still. It ends when the
            victim walks off, a fight breaks out or the thief leaves. Whoever is caught is
            the one the victim goes for.

  boxring, boxear, boxdeath  issues 50 and 51. Boxing in New Reno: the one who signed up is
            in the ring, the others watch and are neither pulled into it nor given turns.
            An ear bitten off is the boxer's, with the point of Charisma. A death in the
            ring ends the match, not the game for the others.

  teamhit   one player hits another in a fight: it still ends when the enemy is dead.
  charge    a charge armed by player 2 is theirs: perk, kill, and no fight among the party.
  boxdrop, boxaway
            the boxer disconnects in a round, or between rounds: the match is lost, the
            gear is back and the others can move.

  trap      issue 55. The host walks onto the first spear trap of the Temple of Trials.
            Its script asks for the walker's dodge (or flinch) once for every hex the
            spear flies; the players must be sent it once, as the real engine plays it
            once (v1.4.2 sent every one, and the walker dodged ten times in a row).

--expect-defect inverts the checks of the fix, to show each defect on an older build.

Nothing here touches a live world: point it at a sandbox. Each mode empties the sandbox's
save slots and working maps first.

usage: python -u issue_wire_proof.py <timer|templexp|rest|cancel|create|reach|retry|lvlsfx|ownline|joinfreeze|entryring|sneakrun|hostplace|companions|dogs|rocks|armoroff|bess|bunload|gestures|pronekill|orders|trap|orderspages|healcap|deadentry|vaultsuit|horrigan|cartracks|rotkeys|drugtravel|drugdeath|renocar|renotheft|caveladder|cavestuck|askexit|exitplain|floorlight|chestclose|skinning|templechest|laddie|gangwar|scenelock|reviewpick|brahminnight|twofloors|stealalone|stealends|stealcaught|boxring|boxear|boxdeath|teamhit|charge|boxdrop|boxaway|joinwait|all> <f2_server.exe>
                                     <game dir> <net port> <cmd port> [--expect-defect]
                                     [--no-crouch-check]
"""
import glob, os, re, shutil, socket, struct, subprocess, sys, threading, time

args = [a for a in sys.argv[1:] if not a.startswith("--")]
expect_defect = "--expect-defect" in sys.argv
# `reach` on v1.3.2 shows issue 13 itself; its crouch check (bugs/059) is about v1.4.1.
no_crouch_check = "--no-crouch-check" in sys.argv
what, server_exe, gamedir, port, cmdport = args[0], args[1], args[2], int(args[3]), int(args[4])

NL = chr(10)
EVENT_MAP_TRANSITION = 11
EVENT_COMBAT_ENTER = 12
EVENT_CONSOLE = 16
DYNAMITE = 51
SPEAR = 7
RAIDER = "0x010000EE"
WEAK_PEASANT = 0x01000040
CAPS = 41
ARVILLAG = 4
logpath = os.path.join(gamedir, "issue-wire-proof-server.log")
results = []
srv = None
log = None
clients = []


def check(name, ok, detail=""):
    results.append((name, ok, detail))
    print(("PASS " if ok else "FAIL ") + name + ("  [" + detail + "]" if detail else ""))


def fixed(name, ok, detail=""):
    """A check of the fix: inverted when the defect is being shown."""
    if expect_defect:
        check("(defect shown) NOT: " + name, not ok, detail)
    else:
        check(name, ok, detail)


class Client:
    """A fake player: a wire connection that logs in by name and keeps the stream."""

    def __init__(self, tag):
        self.tag = tag
        self.buf = bytearray()
        self.read_to, self.by_type = 10, {}
        self.s = socket.create_connection(("127.0.0.1", port), timeout=60)
        self.stop = threading.Event()
        threading.Thread(target=self.drain, daemon=True).start()
        clients.append(self)

    def drain(self):
        while not self.stop.is_set():
            try:
                data = self.s.recv(65536)
                if not data:
                    return
                self.buf += data
            except Exception:
                return

    def send(self, line, wait=0.4):
        self.s.sendall((line + NL).encode())
        time.sleep(wait)

    def events(self, wanted):
        """Bodies of every event of type `wanted` in the stream so far.
        Frame: 18-byte header (u32 seq, u32 sim, u32 payload length, u16 count, u32 entry
        base). Event: u8 type, u8 flags, u16 length."""
        # Each frame is read once: a proof asks again and again while it waits for something.
        size = len(self.buf)
        if size >= 4 and bytes(self.buf[:4]) != b"F2NS":
            return []
        while self.read_to + 18 <= size:
            head = self.read_to
            length = struct.unpack("<I", bytes(self.buf[head + 8:head + 12]))[0]
            if head + 18 + length > size:
                break
            payload = bytes(self.buf[head + 18:head + 18 + length])
            self.read_to += 18 + length
            ep = 0
            while ep + 4 <= len(payload):
                etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
                self.by_type.setdefault(etype, []).append(payload[ep + 4:ep + 4 + elen])
                ep += 4 + elen
        return list(self.by_type.get(wanted, []))

    def sim_times(self):
        """The sim clock stamped on every frame in the stream so far, in order."""
        data = bytes(self.buf)
        stamps = []
        if data[:4] != b"F2NS":
            return stamps
        pos = 10
        while pos + 18 <= len(data):
            length = struct.unpack_from("<I", data, pos + 8)[0]
            if pos + 18 + length > len(data):
                break
            stamps.append(struct.unpack_from("<I", data, pos + 4)[0])
            pos += 18 + length
        return stamps

    def console(self):
        """Every console line so far, as (text, addressee netId, channel)."""
        lines = []
        for body in self.events(EVENT_CONSOLE):
            if len(body) < 2:
                continue
            n = struct.unpack_from("<H", body, 0)[0]
            tail = body[2 + n:]
            lines.append((body[2:2 + n].decode("latin1"),
                          struct.unpack_from("<i", tail, 0)[0] if len(tail) >= 4 else 0,
                          struct.unpack_from("<i", tail, 4)[0] if len(tail) >= 8 else 0))
        return lines

    def close(self):
        self.stop.set()
        try:
            self.s.close()
        except Exception:
            pass


def admin(line, wait=1.0):
    s = socket.create_connection(("127.0.0.1", cmdport), timeout=5)
    s.sendall((line + NL).encode())
    time.sleep(0.4)
    s.settimeout(0.6)
    out = b""
    try:
        while True:
            chunk = s.recv(65536)
            if not chunk:
                break
            out += chunk
    except socket.timeout:
        pass
    s.close()
    time.sleep(wait)
    return out.decode(errors="replace").strip()


def logtext():
    if log is not None and not log.closed:
        log.flush()
    return open(logpath, encoding="utf-8", errors="replace").read()


def wipe_sandbox():
    for path in glob.glob(os.path.join(gamedir, "data", "SAVEGAME", "SLOT*")):
        shutil.rmtree(path, ignore_errors=True)
    for path in glob.glob(os.path.join(gamedir, "data", "MAPS", "*.SAV")):
        os.remove(path)


def boot(mapname, load_slot=None, extra=None):
    """Start the server on a map, or (load_slot) on a save made earlier in the same proof:
    the sandbox is then left as it is and the log is appended to."""
    global srv, log
    if load_slot is None:
        wipe_sandbox()
    env = dict(os.environ)
    for name in list(env):
        if name.startswith("F2_"):
            env.pop(name)
    env.update({"F2_SERVER_NET": str(port), "F2_SERVER_CMD": str(cmdport),
                "F2_SERVER_PACE_MS": "100", "F2_AUTOSAVE_SECS": "0", "F2_SERVER_KEEPALIVE": "1",
                "F2_TRACE_EVENTS": "1"})
    env.update(extra or {})
    if load_slot is None:
        env["F2_SERVER_MAP"] = mapname
    else:
        env["F2_SERVER_LOAD"] = str(load_slot)
    log = open(logpath, "w" if load_slot is None else "a")
    srv = subprocess.Popen([server_exe], cwd=gamedir, env=env, stdout=log, stderr=subprocess.STDOUT)
    time.sleep(7)
    if srv.poll() is not None:
        # The bots would otherwise talk to whatever else holds the ports.
        raise SystemExit("the server did not start (exit %s): is another one on ports %d/%d? See %s"
                         % (srv.returncode, port, cmdport, logpath))


def shutdown():
    global srv, log
    for client in clients:
        client.close()
    del clients[:]
    try:
        admin("quit", 1)
    except Exception:
        pass
    time.sleep(1.5)
    if srv is not None and srv.poll() is None:
        srv.kill()
    srv = None
    if log is not None:
        log.close()
    log = None


def net_of_slot(slot):
    rows = re.findall(r"\[actors\] srv slot=%d obj=\S+ netId=(-?\d+)" % slot, logtext())
    return int(rows[-1]) if rows else None


def two_players():
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    return host, second


def prove_timer():
    boot("arvillag.map")
    host, second = two_players()
    host_net, second_net = net_of_slot(0), net_of_slot(1)
    check("two players are in", host_net is not None and second_net is not None,
          "netIds %s and %s" % (host_net, second_net))
    admin("give %d" % DYNAMITE, 1.0)
    host.send("useitem_armexplosive %d 180" % DYNAMITE, 3.0)
    check("the host armed the charge", "useitem_armexplosive pid=%d seconds=180" % DYNAMITE in logtext())

    lines = second.console()
    you = [(text, addr) for text, addr, _ch in lines if text.startswith("You set the timer")]
    theirs = [(text, addr) for text, addr, _ch in lines if "sets the timer" in text]
    fixed("'You set the timer.' is addressed to the host alone",
          len(you) >= 1 and all(addr == host_net for _t, addr in you), repr(you[:2]))
    fixed("the second player is told 'Tester sets the timer.'",
          any(text == "Tester sets the timer." and addr == second_net for text, addr in theirs), repr(theirs[:2]))
    shutdown()


def prove_templexp():
    boot("arcaves.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    before = len(host.console())
    admin("entermap %d" % ARVILLAG, 3.0)
    for _ in range(4):
        admin("movdone", 1.5)
    time.sleep(3)
    # The arrival itself, off the wire: EVENT_MAP_TRANSITION carries (map index, elevation).
    moves = [struct.unpack_from("<i", body, 0)[0] for body in host.events(EVENT_MAP_TRANSITION)
             if len(body) >= 4]
    check("the party arrived in Arroyo (the server told the player to change map)", ARVILLAG in moves,
          "map transitions %s" % moves)
    arrived = [line for line, _addr, _ch in host.console()[before:]]
    gained = [line for line in arrived if "experience" in line.lower()]
    fixed("the Temple's 'You gain ... experience points' line reaches the players",
          len(gained) >= 1, repr(gained[:2]))
    fixed("so do the rest of the lines the village prints on arrival",
          len(arrived) >= 3, "%d lines: %r" % (len(arrived), arrived[:4]))
    shutdown()


def rest_hp(text):
    return [int(hp) for hp in re.findall(r"control rest slot=0 3:00 kind=0 outcome=0 hp=(\d+)", text)]


def prove_rest():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("hurt 10", 1.0)
    # The operator's rest reports the hit points; one minute of it reads them (and counts
    # that one minute, which changes nothing below: 1 + 169 is still short of 180).
    out = admin("rest 1", 1.0)
    start = re.findall(r"hp (\d+) -> (\d+)", out)
    hurt = int(start[0][1]) if start else None
    host.send("rest 180", 4.0)
    host.send("rest 180", 4.0)
    hps = rest_hp(logtext())
    check("the host is hurt and two three-hour rests ran", hurt is not None and len(hps) == 2,
          "hp %s, then after each rest %s" % (hurt, hps))
    if hurt is not None and len(hps) == 2:
        check("the first three-hour rest heals nothing (169 of the 180 minutes, vanilla rounding)",
              hps[0] == hurt, "hp %d then %d" % (hurt, hps[0]))
        fixed("the second three-hour rest heals, because the count carried over", hps[1] > hps[0],
              "hp %d then %d" % (hps[0], hps[1]))
    shutdown()


def prove_deadrest():
    # bugs/136: the healing of a rest or of a trip went to the dead as well.
    boot("arvillag.map")
    host, second = two_players()

    def hp(slot):
        out = re.findall(r"hp (-?\d+) -> (-?\d+)", admin("rest 1 %d" % slot, 0.3))
        return int(out[-1][1]) if out else None

    for dead, client, who in ((1, host, "second"), (0, second, "first")):
        full = hp(dead)
        admin("kill %d" % dead, 1.0)
        gone = hp(dead)
        for _ in range(3):  # a player's own rests, whose minutes add up; the operator's start over
            client.send("rest 180", 2.0)
        lying = hp(dead)
        admin("revive %d" % dead, 1.5)
        up = hp(dead)
        for _ in range(3):
            client.send("rest 180", 2.0)
        later = hp(dead)
        fixed("hours after the %s player died they still have no hit points" % who, gone == 0 and lying == 0,
              "%s, dead %s, hours later %s" % (full, gone, lying))
        check("a revive gives them one, and from then on a rest heals them", up == 1 and (later or 0) > 1,
              "%s, hours later %s" % (up, later))
    shutdown()


def created_players(first, second):
    """Two players with characters of their own: seven numbers, three tags and two traits each."""
    pair = []
    for name, sheet_line in (("Tester", first), ("Brother", second)):
        client = Client(name)
        time.sleep(1.5)
        client.send("create %s" % sheet_line, 0.5)
        client.send("login %s" % name, 2.5)
        pair.append(client)
    pair[0].net, pair[1].net = net_of_slot(0), net_of_slot(1)
    return pair


def prove_pariah():
    # The pariah dog takes the luck of the player it joins and gives it back when it dies: to
    # dude_obj, who is then the player who killed it. That one kept the other's luck for good and
    # the cursed one stayed cursed. The second player is cursed here, the first one kills the dog.
    # The Restoration Project's dog does it with set_pc_base_stat (--game rpu).
    # And the dog's script ended with an error as soon as a player passed its roll of luck.
    PARIAH_DOG, PARIAH_SCRIPT, BOZAR, FMJ_223, POWER_ARMOR = 16777600, 1098, 350, 34, 3
    boot("desert1.map", extra={"F2_SERVER_PACE_MS": "25", "F2_SERVER_DEBUG_LOG": "1"})
    host, second = created_players("5 6 5 5 5 9 5 -1 -1 -1 -1 -1", "5 5 5 5 5 5 10 -1 -1 -1 -1 -1")

    def luck(slot):
        found = re.findall(r"\blk\s+base (-?\d+), current (-?\d+)", admin("stat %d" % slot, 0.0).lower())
        return int(found[-1][1]) if found else None

    def spawn_dog():
        admin_lines(["spawn %d 1 %d %d" % (PARIAH_DOG, at, PARIAH_SCRIPT)], 0.1)
        return int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % PARIAH_DOG, logtext())[-1])

    def dog_at():
        moves = re.findall(r"MOVE\s+net=%d -?\d+->(\d+)" % dog, logtext())
        return int(moves[-1]) if moves else at

    def dog_dead():
        return any("Dog" in line[0] and re.search("kill|die|dead", line[0]) for line in host.console())

    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin_lines(["xp 0 200000", "stat 0 st 9", "sp 0 400"] + ["skillup 0 1"] * 60
                + ["giveto 0 %d" % FMJ_223] * 6 + ["giveto 0 %d" % BOZAR, "giveto 0 %d" % POWER_ARMOR], 0)
    for pid, hand in ((POWER_ARMOR, 2), (BOZAR, 1)):
        net = pack_net(host, pid)
        host.send("invopen", 0.2)
        host.send("invwield %s %d" % (net, hand), 0.4)
        host.send("invclose", 0.1)
    host.send("hand 1", 0.1)

    # The first player goes away and the dog comes up beside the second. One dog at a time: each
    # remembers the luck it took itself.
    admin_lines(["place 0 %d" % (at + 1000), "stat 1 lk 2"], 0.1)
    before = [luck(0), luck(1)]
    dog = spawn_dog()
    until = time.time() + 20
    while time.time() < until and luck(1) == before[1]:  # it joins at the first roll that fails
        admin_lines(["timeskip 1"], 0.5)
    cursed = [luck(0), luck(1)]
    check("the dog's bad luck is the second player's alone", cursed == [before[0], 1], "%s, then %s" % (before, cursed))

    bursts = 0
    while bursts < 8 and not dog_dead():
        bursts += 1
        admin("place 0 %d" % (dog_at() + 5), 0)
        mark, until = len(turn_starts(host)), time.time() + 5
        host.send("cstart", 0.3)
        while time.time() < until:
            turns = turn_starts(host)[mark:]
            if turns and turns[-1] == host.net:
                break
            if turns and turns[-1] == second.net:
                second.send("cendturn", 0.05)
            time.sleep(0.05)
        host.send("reload 1", 0.2)
        # The dog stands still in the first player's turn: up beside it, the second out of the way.
        tile = dog_at()
        admin_lines(["place 1 %d" % (tile + 3000), "place 0 %d" % (tile + 1), "crithit 0"], 0)
        host.send("cattack %d 2" % dog, 0.9)
        for _ in range(3):
            host.send("cendturn", 0.05)
            second.send("cendturn", 0.15)
    after = [luck(0), luck(1)]
    check("the first player killed the dog", dog_dead(), "%d bursts, %s" % (bursts, [line[0] for line in host.console()][-4:]))
    fixed("the one who was cursed has their luck back, the one who killed the dog keeps their own", after == before,
          "%s before, %s cursed, %s after" % (before, cursed, after))

    # Luck of 10 passes every roll.
    admin_lines(["place 1 %d" % at, "stat 1 lk 10"], 0.1)
    spawn_dog()
    for _ in range(4):
        admin_lines(["timeskip 1"], 0.4)
    with open(os.path.join(gamedir, "f2_server-debug.log"), errors="replace") as log:
        errors = re.findall(r"(Error during execution:[^\n]*)\n[^\n]*ecpariah", log.read(), re.I)
    fixed("the dog's script goes on after a player passes its roll of luck", not errors, str(errors[:1]))
    shutdown()


def sheet(slot):
    return admin("sheet %d" % slot, 0.3)


def skill_value(text, skill, nth=-1):
    values = re.findall(r"control skillup slot=1 skill=%d rc=0 value=(-?\d+)" % skill, text)
    return int(values[nth]) if values else None


def prove_cancel():
    boot("arvillag.map")
    host, second = two_players()
    admin("sp 1 20", 0.5)
    admin("xp 1 80000", 1.0)
    admin("stat 1 in 8", 0.5)  # Educated needs Intelligence 6
    start = sheet(1)
    check("the second player has points and owed perks to spend", "unspent" in start, start)

    # Spend, then Cancel.
    mark = len(logtext())
    second.send("sheetopen")
    for _ in range(3):
        second.send("skillup 0")
    second.send("perkpick 18")  # Educated: +2 unspent points on top of the perk
    second.send("perkpick 51")  # Tag!, which owes a follow-up...
    second.send("tagpick 12")   # ...answered with a fourth tagged skill
    for _ in range(2):
        second.send("skillup 12")
    spent = sheet(1)
    session = logtext()[mark:]
    picks = len(re.findall(r"control perkpick slot=1 perk=\d+ rc=0", session))
    check("the spends landed before the Cancel: three points, Educated (+2 points), Tag! and a"
          " fourth tag, two points in it", spent != start and "skillup slot=1 skill=0 rc=0" in session
          and picks == 2 and "control tagpick slot=1 a=12 b=-1 rc=0" in session,
          "%s; %d perk picks taken" % (spent, picks))
    first_small_guns = skill_value(session, 0, 0)
    second.send("sheetcancel", 0.8)
    second.send("sheetclose", 0.8)
    after = sheet(1)
    fixed("after Cancel the row is back where it was: points, level, owed perks, tags",
          after == start, "before %s | after %s" % (start, after))

    # The skill values themselves: the next point bought must cost the same and land on
    # the same value as the first one did before the Cancel.
    mark = len(logtext())
    second.send("sheetopen")
    second.send("skillup 0")
    again = skill_value(logtext()[mark:], 0, 0)
    second.send("sheetcancel", 0.8)
    second.send("sheetclose", 0.8)
    fixed("after Cancel the skill values are back too (the same point lands on the same value)",
          again is not None and again == first_small_guns, "%s then %s" % (first_small_guns, again))

    # Done keeps what was spent.
    before_done = sheet(1)
    second.send("sheetopen")
    second.send("skillup 0")
    second.send("skillup 0")
    second.send("sheetclose", 0.8)
    after_done = sheet(1)
    points = lambda text: int(re.findall(r"unspent (-?\d+)", text)[0]) if "unspent" in text else None
    check("a sheet closed with Done keeps its spends",
          points(before_done) is not None and points(after_done) is not None
          and points(after_done) < points(before_done), "unspent %s then %s" % (points(before_done), points(after_done)))
    shutdown()


def prove_create():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    new = Client("Sister")
    time.sleep(2.5)
    new.send("create 5 6 5 7 6 6 5 -1 -1 -1 -1 -1 1 30", 0.5)
    new.send("login Sister", 5.0)
    old = Client("Olduser")
    time.sleep(2.5)
    old.send("create 5 5 5 5 5 5 5 -1 -1 -1 -1 -1", 0.5)
    old.send("login Olduser", 5.0)
    text = logtext()
    made = re.findall(r"\[create\] slot=(\d+) SPECIAL:[ \d]+ maxhp=\d+ hp=\d+(.*)", text)
    check("both characters were created", len(made) >= 2, repr(made[:3]))
    sister = [rest for slot, rest in made if slot == "1"]
    olduser = [rest for slot, rest in made if slot == "2"]
    fixed("the character created female and 30 is female and 30",
          len(sister) == 1 and "gender=1 age=30" in sister[0], repr(sister[:1]))
    body = lambda rest: int(re.findall(r"fid=0x([0-9A-Fa-f]+)", rest)[0], 16) & 0xFFF if "fid=0x" in rest else None
    fixed("and she is in the female body, not the male one the row was seeded with",
          len(sister) == 1 and len(olduser) == 1 and body(sister[0]) is not None
          and body(sister[0]) != body(olduser[0]),
          "body art %s vs %s" % (body(sister[0]) if sister else None, body(olduser[0]) if olduser else None))
    check("a creation line from an older client still works: male, 25",
          len(olduser) == 1 and ("gender=0 age=25" in olduser[0] or "gender" not in olduser[0]), repr(olduser[:1]))
    shutdown()


def attempt(text, spear):
    """One pickup attempt, read off the server log: when the spear left the ground (the
    index of its DISCONNECT, or None), how many steps the host had walked by then, and the
    fixed server's own verdict line."""
    lines = text.splitlines()
    gone = next((i for i, line in enumerate(lines) if "DISCONNECT net=%d " % spear in line), None)
    steps = [i for i, line in enumerate(lines) if re.search(r"\[evt\] MOVE\s+net=1 ", line)]
    before = sum(1 for i in steps if gone is None or i < gone)
    verdict = re.findall(r"\[cpickup\] critter=1 item_net=%d (taken|NOT taken)[^(]*\(critter tile (-?\d+),"
                         r" item was at tile (-?\d+), distance now (\d+)\)" % spear, text)
    return gone, before, len(steps), (verdict[0] if verdict else None)


def reach_attempt(distance):
    """Boot, drop a spear where the host stands, move the host `distance` tiles on, start a
    fight, and have the host go for the spear (the actionPickUp an NPC's weapon hunt calls).
    Returns the attempt as read off the log, and the spear's netId."""
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("give %d" % SPEAR, 0.5)
    admin("drop %d" % SPEAR, 1.0)
    dropped = re.findall(r"CONNECT net=(\d+) pid=%d tile=%d " % (SPEAR, start), logtext())
    spear = int(dropped[-1]) if dropped else -1
    admin("warp %d" % distance, 1.0)
    host.send("cstart", 3.0)
    ready = spear > 0 and len(host.events(EVENT_COMBAT_ENTER)) >= 1
    mark = len(logtext())
    admin("pickup %d" % SPEAR, 2.0)
    result = attempt(logtext()[mark:], spear)
    ap = re.findall(r"\[cmove-rec\] net=1 toObj=%d ap=(\d+)" % spear, logtext()[mark:])
    # What the viewers were shown for the attempt: the op count of each sequence shipped
    # for the host. Begin, the walk and end are three; the crouch and its sound make five.
    shown = [int(n) for n in re.findall(r"\[presseq\] SEND ops=(\d+) bytes=\d+ actor=1\b", logtext()[mark:])]
    shutdown()
    return ready, result, (int(ap[0]) if ap else None), shown


def prove_retry():
    # The ask that comes with NO action points left (GitHub issue 13, follow-up). The AI's
    # attack loop asks for a weapon on the ground again after a hunt that fell short, and
    # vanilla abandons that ask before it starts (nothing shown, rc -1). v1.4.0 recorded
    # and shipped the crouch from where the critter stood, once per ask, with the weapon
    # still on the ground ("a weird pickup animation loop"). The AI only produces the ask
    # in some turns (a raider that threw the spear and hunts it again), so the host asks
    # here, through the same actionPickUp: with the Bonus Move perk its two free moves
    # keep its turn alive at 0 AP (vanilla's H-12 rule ends a turn at 0 AP and no free
    # moves). Three spears at its feet cost 3 AP each (9 AP -> 0); the fourth lies three
    # hexes off. The server log says which: "[anim-cb] skipped: the sequence's reach check
    # already failed" followed by a shipped sequence is v1.4.0's crouch; "NOT attempted: no
    # action points left" is the fixed refusal.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("xp 0 80000", 1.0)  # levels, so a perk is owed
    host.send("sheetopen", 0.5)
    host.send("perkpick 3", 0.8)  # Bonus Move: two free moves a turn
    host.send("sheetclose", 0.8)
    perk = re.findall(r"control perkpick slot=0 perk=3 rc=(-?\d+)", logtext())
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("give %d" % SPEAR, 0.5)
    admin("drop %d" % SPEAR, 1.0)
    far = re.findall(r"CONNECT net=(\d+) pid=%d tile=%d " % (SPEAR, start), logtext())
    far = int(far[-1]) if far else -1
    admin("warp 3", 1.0)
    here = start + 3
    for _ in range(3):
        admin("give %d" % SPEAR, 0.5)
        admin("drop %d" % SPEAR, 1.0)
    near = [int(n) for n in re.findall(r"CONNECT net=(\d+) pid=%d tile=%d " % (SPEAR, here), logtext())]
    # A raider fourteen hexes past the host keeps the fight on; the spears are out of its
    # perception, so it comes for the host and not for them.
    out = admin("spawn %s 1 %d" % (RAIDER, here + 14), 1.5)
    admin("aggro 1", 3.0)
    ready = far > 0 and len(near) == 3 and "placed 1/1" in out and len(host.events(EVENT_COMBAT_ENTER)) >= 1
    check("the host has Bonus Move, three spears lie at its feet and a fourth three hexes off, a fight is on",
          ready and perk and perk[-1] == "0",
          "perk rc %s; near spears %s, far spear %d; %s" % (perk[-1:] or "none", near, far, out[:40]))
    mark = len(logtext())
    for _ in range(3):
        admin("pickup %d" % SPEAR, 1.5)
    three = logtext()[mark:]
    taken = re.findall(r"\[cpickup\] critter=1 item_net=(\d+) taken", three)
    check("the three spears at the host's feet were taken, 3 AP each, nine in all",
          sorted(int(n) for n in taken) == sorted(near), "taken %s of %s" % (taken, near))
    # The fourth ask, with no AP left.
    mark = len(logtext())
    admin("pickup %d" % SPEAR, 2.5)
    retry = logtext()[mark:]
    still_fighting = len(host.events(EVENT_COMBAT_EXIT)) == 0
    shipped = len(re.findall(r"\[presseq\] SEND ops=\d+ bytes=\d+ actor=1\b", retry))
    refused = "critter=1 item_net=%d NOT attempted: no action points left" % far in retry
    skipped = "reach check already failed" in retry
    gone = "DISCONNECT net=%d " % far in retry
    check("the fight was still on, and it was still the host's turn, when it asked for the fourth",
          still_fighting and "[cmove-rec] net=1 " not in three and ("[cmove-rec]" not in retry or refused),
          "combat exits %d" % len(host.events(EVENT_COMBAT_EXIT)))
    fixed("the ask with no AP left records and ships nothing and takes nothing, as in vanilla",
          shipped == 0 and refused and not skipped and not gone,
          "%d sequences shipped for the host; refused=%s; old skip line=%s; far spear taken=%s"
          % (shipped, refused, skipped, gone))
    if expect_defect:
        check("the old server shipped the crouch from where the host stood, the spear still three hexes off",
              shipped >= 1 and skipped and not gone, "%d shipped, skip line %s, taken %s" % (shipped, skipped, gone))
    shutdown()


EVENT_COMBAT_EXIT = 13


def prove_reach():
    # Out of reach: 12 tiles, more than the host's AP can walk in one turn.
    ready, (gone, stepped, walked, verdict), ap, shown = reach_attempt(12)
    check("far: the spear lies where the host stood, the host is 12 tiles on, a fight is on", ready,
          "host AP %s" % ap)
    fixed("far: this turn's walk (all of the host's AP) cannot reach the spear, so it stays on the ground",
          gone is None and verdict is not None and verdict[0] == "NOT taken" and int(verdict[3]) > 1,
          "walked %d steps; %s" % (walked, "spear taken after %d of them" % stepped if gone is not None
                                   else "verdict %r" % (verdict,)))
    if expect_defect:
        check("far: the old server took it before the host had taken a single step",
              gone is not None and stepped == 0, "spear taken after %d of %d steps" % (stepped, walked))
    # The follow-up (bugs/059): a walk that falls short is shown as a walk and nothing
    # else. v1.4.1 still shipped the crouch and the grab's sound after it, played from
    # where the walker stopped ("tries to pick up a spear from inappropriate range").
    if not no_crouch_check:
        fixed("far: the viewers are shown the walk alone, no crouch at a spear it did not reach",
              shown == [3], "sequences shipped for the host, by op count: %s" % shown)

    # Within reach: 6 tiles, walkable this turn. Taken, after the walk.
    ready, (gone, stepped, walked, verdict), ap, shown = reach_attempt(6)
    check("near: the spear lies where the host stood, the host is 6 tiles on, a fight is on", ready,
          "host AP %s" % ap)
    fixed("near: the walk reaches the spear and only then is it taken",
          gone is not None and walked >= 1 and stepped == walked and verdict is not None and verdict[0] == "taken",
          "walked %d steps, spear taken after %d of them; %r" % (walked, stepped, verdict))
    if not no_crouch_check:
        check("near: the viewers are shown the walk, then the crouch and the grab",
              len(shown) == 1 and shown[0] >= 5, "sequences shipped for the host, by op count: %s" % shown)


EVENT_SFX = 18
EVENT_SNAPSHOT_OBJECT = 8


def sfx_names(client):
    """Every sound effect name streamed to this client so far (EVENT_SFX: u16 length + name)."""
    names = []
    for body in client.events(EVENT_SFX):
        if len(body) >= 2:
            n = struct.unpack_from("<H", body, 0)[0]
            names.append(body[2:2 + n].decode("latin1"))
    return names


def actor_level(slot):
    found = re.findall(r"level (\d+)", admin("sheet %d" % slot, 0.3))
    return int(found[0]) if found else None


def prove_lvlsfx():
    # Issue 21, the server's half. The level-up sound was played where the level is
    # awarded, by the dedicated server, as a broadcast, and only for the host: the host's
    # level-up sounded on every player's screen and nobody else's ever did. The server
    # now sends no sound for it at all; each client plays its own when its sheet row
    # arrives (the screen proof `lvlup` reads that).
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    before = actor_level(0)
    host_mark = len(sfx_names(host))
    second_mark = len(sfx_names(second))
    admin("xp 0 5000", 3.0)
    after = actor_level(0)
    host_sfx = sfx_names(host)[host_mark:]
    second_sfx = sfx_names(second)[second_mark:]
    check("the host went up a level", before is not None and after is not None and after > before,
          "level %s -> %s" % (before, after))
    fixed("the server streams no level-up sound for it (each client plays its own)",
          "levelup" not in host_sfx and "levelup" not in second_sfx,
          "sounds to the host %s, to the second player %s" % (host_sfx[-3:], second_sfx[-3:]))
    if expect_defect:
        check("the old server broadcast the host's level-up sound to the second player",
              "levelup" in second_sfx, "%s" % second_sfx[-3:])
    shutdown()


def prove_ownline():
    # Issue 25. A console line printed while one player's interaction fires (a door
    # script's "You failed to pick the lock" through display_msg, or the engine's own
    # lines) was a broadcast, so every player read it as their own. Now the player who
    # acted gets the line as written, addressed, and everyone else gets it under that
    # player's name. The line used here is the engine's: the host, loaded to its weight
    # limit, picks up a stack it cannot carry ("You cannot pick up that item. You are at
    # your maximum weight capacity."), which takes the same path as a script's line.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    rows = re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=(\d+) pid=\S+ tile=(-?\d+)", logtext())
    nets = {int(slot): int(net) for slot, net, _tile in rows}
    start = int([tile for slot, _net, tile in rows if slot == "0"][-1])
    admin("give %d" % SPEAR, 0.5)
    admin("drop %d" % SPEAR, 1.0)  # one spear at the host's feet
    stack = re.findall(r"CONNECT net=(\d+) pid=%d tile=%d " % (SPEAR, start), logtext())
    stack = int(stack[-1]) if stack else -1
    admin("give %d 200" % SPEAR, 0.5)  # 800 lbs: past any carry weight
    check("both players are in, a spear lies at the feet of the host, who is loaded past its limit",
          1 in nets and stack > 0, "players %s, spear net %d" % (nets, stack))
    host_mark = len(host.console())
    second_mark = len(second.console())
    host.send("get %d" % stack, 3.0)
    # The wire is one stream for every viewer; an addressed line carries the addressee's
    # netId and the other viewers drop it. So the host's stream shows every line, and
    # who each one is for.
    lines = [(t, a) for t, a, _c in host.console()[host_mark:]]
    plain = [t for t, a in lines if a == nets.get(0)]
    named = [t for t, a in lines if a == nets.get(1)]
    everyone = [t for t, a in lines if a == 0]
    check("the pickup was refused with a line", len(lines) >= 1 and "weight" in lines[0][0], "got %r" % lines[:2])
    fixed("the player who acted gets the line as written, addressed to them alone",
          len(plain) == 1 and plain[0].startswith("You cannot pick up") and not everyone,
          "to the host %r; to everyone %r" % (plain[:1], everyone[:1]))
    fixed("everyone else gets it under that player's name",
          len(named) == 1 and len(plain) == 1 and named[0] == "Tester: " + plain[0],
          "to the second player %r" % named[:1])
    if expect_defect:
        check("the old server broadcast one unaddressed line to both",
              len(everyone) == 1 and not plain and not named, "to everyone %r" % everyone[:1])
    shutdown()


EVENT_TURN_START = 14


def turn_starts(client):
    """The actor netId of every TURN_START streamed to this client so far, in order."""
    return [struct.unpack_from("<i", body, 0)[0] for body in client.events(EVENT_TURN_START) if len(body) >= 4]


def wait_for_turn_of(watcher, slot, enders):
    """Wait until the fight sits on `slot`'s turn. `enders` maps a slot to the client
    that ends that slot's turn when it comes up first. True once the turn has held."""
    deadline = time.time() + 60
    ended_at = -1
    while time.time() < deadline:
        turns = turn_starts(watcher)
        if not turns:
            time.sleep(0.2)
            continue
        if turns[-1] == net_of_slot(slot):
            time.sleep(2.0)
            if turn_starts(watcher) == turns:
                return True
            continue
        for other, client in enders.items():
            if turns[-1] == net_of_slot(other) and len(turns) != ended_at:
                ended_at = len(turns)
                client.send("cendturn", 0.5)
        time.sleep(0.2)
    return False


def prove_joinfreeze():
    # Issue 16. A keepalive server froze its world only while NO client was connected; a
    # session that was connected but not yet logged in (the pre-join account query, the
    # creation screen, the load) thawed it with every body unpiloted. A player who had
    # left next to hostiles came back to find the fight had run on during their join,
    # their own turns ending by themselves, eight to ten enemy turns' worth. The world
    # now freezes while no slot is bound.
    #
    # Here the host drops on its OWN turn, which is where a player who quits mid-fight
    # nearly always is (the enemy side takes its turns in a single beat; the fight then
    # sits waiting on the human). The server sits with nobody in, and a connection comes
    # back and waits a while before logging in, like a client busy loading the world.
    #
    # The returning connection IS sent the world while it waits (issue 32: the real client
    # will not log in before it has it), and with it the turn the fight is frozen on. So
    # "frozen" is read off the clock: every frame carries the sim time, and it must not
    # move before the login. The one turn announced with the world must be the host's
    # own, still: a body nobody is bound to has its turn ended at once, so the beat that
    # NOTICED the drop must already be a frozen one (v1.4.1 ran it live, and the player
    # came back a round behind). After the login the turn is said once more, because a
    # client only learns which body is its own when it logs in.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    out = admin("spawn %s 1 %d" % (RAIDER, start + 3), 1.0)
    admin("aggro 1", 1.0)
    held = wait_for_turn_of(host, 0, {})
    fighting = len(host.events(EVENT_COMBAT_ENTER)) >= 1 and "placed 1/1" in out
    host.close()
    clients.remove(host)
    time.sleep(6.0)  # nobody in
    back = Client("Tester")
    time.sleep(4.0)  # connected, not logged in
    own = net_of_slot(0)
    before = turn_starts(back)
    clock = back.sim_times()
    back.send("login Tester", 3.0)
    time.sleep(12.0)  # well inside the 60 s a player's turn waits for them
    after = turn_starts(back)[len(before):]
    mark = len(logtext())
    back.send("cendturn", 3.0)
    moved_on = turn_starts(back)[len(before) + len(after):]

    check("the host was in a fight, on its own turn, when it dropped, and a connection came back",
          fighting and held, out[:40])
    fixed("the world stays frozen while the connection is in but not yet logged in (the clock stands)",
          len(clock) >= 1 and len(set(clock)) == 1,
          "%d frames before the login, sim clock %s" % (len(clock), sorted(set(clock))[:4]))
    fixed("the fight is still on the host's turn when the connection comes back",
          before == [own], "host is %s; turns announced before the login: %s" % (own, before[:12]))
    fixed("after the login the turn is said once more and is still the host's: no enemy acted meanwhile",
          after == [own], "turns after the login: %s" % after[:20])
    if not expect_defect:  # on an older build the fight is somewhere else by now
        check("the turn is theirs to end: ending it is accepted and the fight moves on",
              len(moved_on) >= 1 and "not actor's turn" not in logtext()[mark:],
              "turns after the host ended its turn: %s" % moved_on[:12])
    shutdown()

    # The same for a player who is not the host. Both players leave with the fight
    # waiting on the second player's turn; the second player comes back alone.
    boot("arvillag.map")
    host, second = two_players()
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    out = admin("spawn %s 1 %d" % (RAIDER, start + 3), 1.0)
    admin("aggro 1", 1.0)
    held = wait_for_turn_of(second, 1, {0: host})
    fighting = len(second.events(EVENT_COMBAT_ENTER)) >= 1 and "placed 1/1" in out
    host.close()
    clients.remove(host)
    time.sleep(2.0)  # the second player is still in: the world runs, the turn waits on them
    still = turn_starts(second)
    still_theirs = bool(still) and still[-1] == net_of_slot(1)
    second.close()
    clients.remove(second)
    time.sleep(6.0)  # nobody in
    back = Client("Brother")
    time.sleep(4.0)
    own = net_of_slot(1)
    before = turn_starts(back)
    clock = back.sim_times()
    back.send("login Brother", 3.0)
    time.sleep(8.0)
    own_after = net_of_slot(1)
    after = turn_starts(back)[len(before):]
    mark = len(logtext())
    back.send("cendturn", 3.0)
    moved_on = turn_starts(back)[len(before) + len(after):]

    check("two players were in a fight waiting on the second one when both dropped",
          fighting and held and still_theirs, out[:40])
    fixed("the fight is still on the second player's turn when they come back alone, the clock standing",
          before == [own] and len(set(clock)) == 1,
          "second player is %s; turns announced before the login: %s; sim clock %s"
          % (own, before[:12], sorted(set(clock))[:4]))
    fixed("after the login their turn is said once more, so their client knows it is theirs",
          after == [own_after], "second player is %s; turns after the login: %s" % (own_after, after[:20]))
    if not expect_defect:  # on an older build the fight is somewhere else by now
        check("the turn is theirs to end: ending it is accepted and the fight moves on",
              len(moved_on) >= 1 and "not actor's turn" not in logtext()[mark:],
              "turns after they ended their turn: %s" % moved_on[:12])
    shutdown()


EVENT_DIALOG_NODE = 32
EVENT_PROMPT_ASK = 63


def snapshot_objects(client):
    """(netId, pid, tile, elevation) of every object in the join snapshot so far."""
    rows = []
    for body in client.events(EVENT_SNAPSHOT_OBJECT):
        if len(body) >= 16:
            rows.append(struct.unpack_from("<iiii", body, 0))
    return rows


def last_tiles(client):
    """netId -> (tile, elevation) from the latest snapshot row of each object."""
    tiles = {}
    for net, _pid, tile, elev in snapshot_objects(client):
        tiles[net] = (tile, elev)
    return tiles


def hex_distance(a, b):
    """A rough hex distance (rows are 200 tiles wide)."""
    return max(abs(a % 200 - b % 200), abs(a // 200 - b // 200))


def prove_entryring():
    # Issue 20. The Klamath graze map's enter script moves the player to hex 17704 when
    # the party arrives from the trapping caves (GVAR_LOAD_MAP_INDEX 27 == 13); the party
    # had been ringed around the host at the entering tile, 21 rows away, before that
    # script ran. The fixed server rings everyone again when the script moved the host.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    rows = re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=(\d+) ", logtext())
    nets = {int(slot): int(net) for slot, net in rows}
    admin("gvar 27 13", 0.5)  # "we came from the trapping caves"
    admin("entermap 14", 10.0)  # klagraz, the graze map
    tiles = last_tiles(host)
    host_at = tiles.get(nets.get(0), (None, None))
    second_at = tiles.get(nets.get(1), (None, None))
    moved = "map: the enter script moved the host" in logtext()
    check("both players are in and the party arrived on the graze map (the host left Arroyo's tile)",
          1 in nets and host_at[0] is not None and second_at[0] is not None and host_at[0] != 20517,
          "host %s, second %s" % (host_at, second_at))
    check("the map's enter script moved the host away from the entering tile",
          host_at[0] is not None and hex_distance(host_at[0], 21937) > 6,
          "host at %s, entering tile 21937" % (host_at,))
    distance = hex_distance(host_at[0], second_at[0]) if host_at[0] is not None and second_at[0] is not None else 999
    fixed("the second player stands beside the host, not where the ring was made",
          distance <= 6 and host_at[1] == second_at[1],
          "%d hexes apart; server %s" % (distance, "ringed the party again" if moved else "did not re-ring"))
    if expect_defect:
        check("the old server left the second player where the ring had been made, far from the host",
              distance > 6, "%d hexes apart" % distance)
    shutdown()


def dialog_nodes(client):
    """Every dialog node streamed so far: (speaker netId, driver netId, reply, [option texts])."""
    nodes = []
    for body in client.events(EVENT_DIALOG_NODE):
        try:
            pos = 0
            speaker, driver, _reaction = struct.unpack_from("<iii", body, pos)
            pos += 12
            n = struct.unpack_from("<H", body, pos)[0]
            reply = body[pos + 2:pos + 2 + n].decode("latin1")
            pos += 2 + n
            n = struct.unpack_from("<H", body, pos)[0]
            pos += 2 + n  # audio file name
            pos += 4  # head fid
            count = struct.unpack_from("<H", body, pos)[0]
            pos += 2
            options = []
            for _ in range(count):
                n = struct.unpack_from("<H", body, pos)[0]
                options.append(body[pos + 2:pos + 2 + n].decode("latin1"))
                pos += 2 + n + 4  # text, then its reaction
            nodes.append((speaker, driver, reply, options))
        except struct.error:
            break
    return nodes


def orders_open():
    """Boot, make a spawned villager a party member, talk to him and press Combat Control.
    Returns (the host's seat, the companion's netId, the partyadd reply, how many nodes the
    talk had sent before Combat Control was pressed)."""
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    # A spawned Cassidy (pid 89) wearing the generic villager dialog script (scripts.lst
    # line 10): a map-placed critter has an id below 18000 and never counts as a party
    # member, a spawned one does.
    mark = len(logtext())
    admin("spawn 0x01000059 1 %d 9" % (start + 2), 1.5)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777305", logtext()[mark:])
    villager = int(spawned[-1]) if spawned else -1
    out = admin("partyadd 89", 1.0)
    host.send("talk %d" % villager, 8.0)  # walk-then-talk
    before = len(dialog_nodes(host))
    host.send("dparty", 3.0)
    return host, villager, out, before


def prove_orderspages():
    # Issue 22, follow-up: "'Wear your best armor' doesn't show, it may be because Fallout
    # engine can only show 8 lines of text on one page and this would be the 9th. If I
    # press '9', NPC actually puts the best armor on, but this option is hidden."
    #
    # The one-page Combat Control menu of v1.4.1 had ten lines. It is two pages now: the
    # two one-shots, a line that opens the orders, and Done; then the preset, the six
    # orders and Back. Every page the server sends must fit the eight lines a
    # conversation window shows, and every line must still be reachable.
    host, villager, out, before = orders_open()
    nodes = dialog_nodes(host)
    first = nodes[-1][3] if len(nodes) > before else []
    check("a spawned companion joined the party and the host opened his Combat Control",
          villager > 0 and "rc=0" in out and before >= 1 and len(first) >= 1,
          "companion net %d; %s; first page %r" % (villager, out[:40], first))
    armor = next((i for i, text in enumerate(first) if "best armor" in text.lower()), -1)
    more = next((i for i, text in enumerate(first) if "how you fight" in text.lower()), -1)
    fixed("the page that opens fits the window, with \"Wear your best armor\" on it",
          1 <= len(first) <= 8 and armor >= 0, "%d lines: %r" % (len(first), first))
    second = []
    if more >= 0:
        host.send("dsay %d" % more, 2.5)
        second = dialog_nodes(host)[-1][3]
    # A line arrives with the window's bullet in front of it (character 149 and a space).
    plain = [text.lstrip(chr(149) + " ").strip() for text in second]
    fixed("the orders are one line further in, on a page that fits the window too",
          more >= 0 and len(second) == 8 and plain[0].startswith("Disposition") and second != first,
          "%d lines: %r" % (len(second), plain))
    back = next((i for i, text in enumerate(plain) if text.lower() == "back"), -1)
    again = []
    if back >= 0:
        host.send("dsay %d" % back, 2.5)
        again = dialog_nodes(host)[-1][3]
    fixed("and its last line leads back to the first page", back >= 0 and again == first and len(first) >= 1,
          "back at line %d; then %r" % (back, again))
    host.send("dend", 1.5)
    shutdown()


def prove_orders():
    # Issue 22. A party member's Combat Control is a text node in co-op; it offered the
    # disposition and the six orders, never the window's "use best weapon" and "wear best
    # armor". A villager is made a party member, the host talks to him and presses Combat
    # Control (`dparty`); the node must list the two new lines, and picking one must run
    # the window's handler (the server logs it).
    host, villager, out, before = orders_open()
    talking = before >= 1
    nodes = dialog_nodes(host)
    orders = nodes[-1] if len(nodes) > before else None
    options = orders[3] if orders else []
    weapon = next((i for i, text in enumerate(options) if "best weapon" in text.lower()), -1)
    armor = next((i for i, text in enumerate(options) if "best armor" in text.lower()), -1)
    check("a spawned companion joined the party and the host opened a conversation with him",
          villager > 0 and "rc=0" in out and talking, "companion net %d; %s; nodes %d" % (villager, out[:50], before))
    fixed("the Combat Control node lists \"use your best weapon\" and \"wear your best armor\"",
          orders is not None and weapon >= 0 and armor >= 0, "options %r" % options[:12])
    if weapon >= 0:
        host.send("dsay %d" % weapon, 2.5)
    if armor >= 0:
        host.send("dsay %d" % armor, 2.5)
    host.send("dend", 1.5)
    log = logtext()
    ran = re.findall(r"party orders [^:\n]*: (use best weapon|wear best armor) -> ([^\n]*)", log)
    fixed("picking them runs the window's handlers (the server says what it found)",
          len(ran) == 2, "%r" % ran[:2])
    shutdown()


def toggle_sneak(client):
    """Send the sneak toggle and return the state the server says it is now in."""
    client.send("sneak", 0.8)
    rows = re.findall(r"control sneak=(\d)", logtext())
    return rows[-1] if rows else "?"


def prove_sneakrun():
    # Issue 29: "Sneak stays active while running ... vanilla Fallout 2 sneak turns off while
    # you run, unless you have the Silent running perk. This is not just a visual box bug
    # but NPCs really perceive me as sneaking." Vanilla drops the state in the run click's
    # own handler (_dude_run), which a dedicated server never runs: the run reaches it as a
    # verb. The server only logs the state when it is toggled, so each step ends with a
    # toggle and reads what it turned INTO: "1" means it was off.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])

    first = toggle_sneak(host)
    host.send("mv %d 0" % (start + 3), 3.0)  # a walk
    after_walk = toggle_sneak(host)
    check("sneaking survives a walk (the toggle after it turns it off)", first == "1" and after_walk == "0",
          "on: %s; toggled after the walk: %s" % (first, after_walk))

    again = toggle_sneak(host)
    host.send("mv %d 1" % start, 3.0)  # a run
    after_run = toggle_sneak(host)
    fixed("a run ends sneaking (the toggle after it turns it back ON)", again == "1" and after_run == "1",
          "on: %s; toggled after the run: %s" % (again, after_run))

    # With Silent Running the run keeps it. The perk wants level 6, Agility 6 and Sneak 50.
    if after_run == "1":
        toggle_sneak(host)  # off, for a clean start
    admin("xp 0 80000", 1.0)
    admin("sp 0 99", 0.5)
    host.send("sheetopen", 0.5)
    for _ in range(60):
        host.send("skillup 8", 0.02)
    host.send("perkpick 15", 0.8)
    host.send("sheetclose", 0.8)
    perk = re.findall(r"control perkpick slot=0 perk=15 rc=(-?\d+)", logtext())
    silent_on = toggle_sneak(host)
    host.send("mv %d 1" % (start + 3), 3.0)
    silent_after = toggle_sneak(host)
    check("with Silent Running a run keeps the sneak (the toggle after it turns it off)",
          perk[-1:] == ["0"] and silent_on == "1" and silent_after == "0",
          "perk rc %s; on: %s; toggled after the run: %s" % (perk[-1:], silent_on, silent_after))
    shutdown()


def walkable_from(dat, map_name, elev, start):
    """The hexes of a shipped map a player can walk to from `start`: walls and scenery
    stop him, unlocked doors and critters do not, and an exit grid leads off the map."""
    raw = dat.get("maps/%s.map" % map_name)
    head = struct.unpack(">10i", raw[20:60])
    flags = head[5]
    pos = 236 + 4 * (max(head[3], 0) + max(head[7], 0))
    pos += 40000 * sum(1 for bit in (2, 4, 8) if not flags & bit)
    subtypes = {}

    def ints(n=1):
        nonlocal pos
        values = struct.unpack(">%di" % n, raw[pos:pos + 4 * n])
        pos += 4 * n
        return values[0] if n == 1 else values

    def subtype(pid):
        if pid not in subtypes:
            folder = {0: "items", 2: "scenery"}[pid >> 24]
            names = dat.text("proto/%s/%s.lst" % (folder, folder)).split()
            proto = dat.get("proto/%s/%s" % (folder, names[(pid & 0xFFFFFF) - 1]))
            subtypes[pid] = struct.unpack(">9i", proto[:36])[8]
        return subtypes[pid]

    def read_object():
        v = ints(18)
        o = {"tile": v[1], "type": (v[8] >> 24) & 15, "flags": v[9] & 0xFFFFFFFF, "pid": v[11] & 0xFFFFFFFF,
             "door": False, "locked": False, "exit": False}
        count = ints(3)[0]
        kind = o["pid"] >> 24
        if kind == 1:
            ints(11)
        else:
            data = ints() & 0xFFFFFFFF
            if kind == 0:
                item = subtype(o["pid"])
                if item == 3:
                    ints(2)
                elif item in (4, 5, 6):
                    ints()
            elif kind == 2:
                scenery = subtype(o["pid"])
                if scenery == 0:
                    o["door"], o["locked"] = True, bool(ints() & 0x02000000)
                elif scenery in (1, 2):
                    ints(2)
                elif scenery in (3, 4):
                    ints(1 if struct.unpack(">i", raw[:4])[0] == 19 else 2)
            elif kind == 5 and 16 <= (o["pid"] & 0xFFFFFF) <= 23:
                ints(4)
                o["exit"] = True
        for _ in range(count):
            ints()
            read_object()
        return o

    for _ in range(5):  # the map's scripts
        n = ints()
        if n:
            for _ in range((n + 15) // 16):
                for _ in range(16):
                    sid = ints() & 0xFFFFFFFF
                    ints()
                    if sid >> 24 == 1:
                        ints(2)
                    elif sid >> 24 == 2:
                        ints()
                    ints(14)
                ints(2)
    ints()
    objects = []
    for level in range(3):
        for _ in range(ints()):
            o = read_object()
            if level == elev:
                objects.append(o)

    steps = ((-1, 199, 200, 201, 1, -200), (-201, -1, 200, 1, -199, -200))

    def neighbours(t):
        if t < 200 or t >= 39800 or t % 200 in (0, 199):
            return []
        return [t + d for d in steps[t % 200 & 1]]

    blocked, exits = set(), set()
    for o in objects:
        if not 0 <= o["tile"] < 40000 or o["flags"] & 0x01:
            continue
        if o["exit"]:
            exits.add(o["tile"])
        if o["flags"] & 0x10 or o["type"] not in (2, 3) or (o["door"] and not o["locked"]):
            continue
        blocked.add(o["tile"])
        if o["flags"] & 0x800:
            blocked.update(neighbours(o["tile"]))
    seen, queue = {start}, [start]
    for t in queue:
        if t != start and t in exits:
            continue
        for n in neighbours(t):
            if n not in seen and n not in blocked:
                seen.add(n)
                queue.append(n)
    return seen


def prove_placewalk():
    # A full party arriving was put on the first free hexes of six straight lines around
    # the first player, wall or no wall: at these arrival points some of eight players
    # stood outside the cave or in a closed pocket and could not walk to the others.
    import f2data

    dat = f2data.Dat(gamedir)
    maps = f2data.maps_txt_sections(dat)
    boot("arvillag.map", extra={"F2_SERVER_PLAYERS": "8"})
    two_players()
    for i in range(2, 8):
        client = Client("P%d" % i)
        time.sleep(1.0)
        client.send("login P%d" % i, 1.5)
    # (map, the tile an exit or stairway leads to, or none for the map's own entrance)
    for index, tile in ((106, None), (41, None), (119, None), (11, 16948), (51, None)):
        name = maps[index]["map_name"].lower()
        admin("entermap %d" % index if tile is None else "entermapat %d %d" % (index, tile), 5.0)
        admin("movdone", 0.3)
        admin("dend", 0.3)
        rows = {}
        for slot, at, elev in re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=-?\d+ pid=\S+ tile=(-?\d+) elev=(\d)",
                                         logtext()):
            rows[int(slot)] = (int(at), int(elev))
        host, elev = rows[0]
        reach = walkable_from(dat, name, elev, host)
        cut = [(slot, at) for slot, (at, level) in sorted(rows.items())
               if slot and (level != elev or (at not in reach and hex_distance(at, host) > 1))]
        fixed("%s: all eight can walk to the first player" % name, len(rows) == 8 and not cut,
              "first at %d, cut off %s" % (host, cut))
        taken = [at for at, _level in rows.values()]
        check("%s: no two players on one hex" % name, len(set(taken)) == len(taken), str(sorted(taken)))
    shutdown()


def prove_hostplace():
    # Issue 20: "If the quest initiator (speaker) is not the host, only the speaker gets
    # correctly spawned. Other player gets spawned into the woods (depending on his current
    # position at Klamath downtown)." A map change a script asks for (load_map, with no
    # tile named) runs under the scope of the player whose dialog or use ran the script.
    # The load put that player on the map's entering tile and every OTHER player beside
    # them, counting from slot 1: when the asker was not the host, the host was neither,
    # and kept the tile number it had on the map it had just left.
    #
    # Two players stand in Arroyo. The second one asks for the trip to the Den (the
    # operator's `entermapas`, which stages the transition a script's load_map would).
    boot("arvillag.map")
    host, second = two_players()
    nets = {int(slot): int(net) for slot, net in re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=(\d+) ", logtext())}
    host_before = last_tiles(host).get(nets.get(0), (None, None))
    trips_before = len(host.events(EVENT_MAP_TRANSITION))
    admin("entermapas 6 1", 10.0)
    nets = {int(slot): int(net) for slot, net in re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=(\d+) ", logtext())}
    tiles = last_tiles(host)
    host_at = tiles.get(nets.get(0), (None, None))
    second_at = tiles.get(nets.get(1), (None, None))
    arrived = len(host.events(EVENT_MAP_TRANSITION)) > trips_before
    check("two players were in Arroyo and the second one's trip took the party to another map",
          1 in nets and arrived and host_at[0] is not None and second_at[0] is not None,
          "host was at %s; now host %s, second %s" % (host_before, host_at, second_at))
    distance = hex_distance(host_at[0], second_at[0]) if host_at[0] is not None and second_at[0] is not None else 999
    fixed("the host stands beside the player who asked for the trip",
          distance <= 6 and host_at[1] == second_at[1], "%d hexes apart" % distance)
    if expect_defect:
        check("the old server left the host on the tile number it had in Arroyo",
              host_at[0] == host_before[0], "host tile before %s, after %s" % (host_before[0], host_at[0]))
    shutdown()


def companion_row():
    """The operator's `party` line for the first companion: (tile, elevation, owner slot).
    The owner is None on a build whose listing does not print it."""
    out = admin("party", 0.3)
    row = re.search(r"\[1\] .*? tile=(-?\d+)(?: elev=(-?\d+) owner=(-?\d+))?", out)
    if row is None:
        return None, None, None
    return (int(row.group(1)), int(row.group(2)) if row.group(2) is not None else None,
            int(row.group(3)) if row.group(3) is not None else None)


def player_rows():
    """slot -> (tile, elevation) of every player body, off the server log's actor lines."""
    rows = {}
    for slot, tile, elev in re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+) elev=(-?\d+)",
                                       logtext()):
        rows[int(slot)] = (int(tile), int(elev))
    return rows


def prove_companions():
    # Issues 20 and 41 (bugs/067), the companions' half: "If current Companion Owner uses
    # the ladder, Companion refuses to go to the Next Elevation ... and starts to follow a
    # remaining Player"; "if a Player who doesn't own the Companion uses the ladder,
    # Companion still gets teleported"; "Recruitable NPCs aren't following players to some
    # maps". And the rule the reporter asked for: "Companion should belong to the Player
    # whom he originally followed."
    #
    # Two players and a spawned companion (Cassidy, wearing the generic villager script)
    # that follows the SECOND player. `elevate <slot> <floor>` puts one player on another
    # floor where they stand, as a ladder's script does.
    boot("arvillag.map")
    host, second = two_players()
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("spawn 0x01000059 1 %d 9" % (start + 2), 1.5)
    out = admin("partyadd 89 1", 1.0)
    tile0, elev0, owner0 = companion_row()
    check("two players stand in Arroyo with a companion that follows the second one",
          "rc=0" in out and tile0 is not None, "%s; companion at tile %s" % (out[:70], tile0))

    # The owner takes the ladder: the companion goes with them.
    admin("elevate 1 1", 2.0)
    tile1, elev1, _owner = companion_row()
    fixed("its owner changed floor and the companion went with them",
          elev1 == 1, "companion on floor %s (tile %s)" % (elev1, tile1))
    # The other player follows up, then goes back down: not theirs, so it is left alone.
    admin("elevate 0 1", 2.0)
    admin("elevate 0 0", 2.0)
    tile2, elev2, _owner = companion_row()
    fixed("the other player changed floor twice and the companion stayed where it stood",
          elev2 == 1 and tile2 == tile1, "floor %s -> %s, tile %s -> %s" % (elev1, elev2, tile1, tile2))

    # With nobody recorded as its owner it keeps to whoever is on its floor, and goes with
    # a player who leaves it alone there.
    admin("partyadd 89 -1", 1.0)
    admin("elevate 0 1", 2.0)  # both players are on floor 1 with it now
    admin("elevate 0 0", 2.0)  # the host leaves: the second player is still there
    _tile, elev3, _owner = companion_row()
    admin("elevate 1 0", 2.0)  # the second player leaves too: it would be alone
    _tile, elev4, _owner = companion_row()
    fixed("with no owner recorded it stays while a player is on its floor and follows the last one off it",
          elev3 == 1 and elev4 == 0, "after the first player left: floor %s; after the last one: floor %s" % (elev3, elev4))

    # A map change the second player asks for: the companion arrives beside its owner.
    admin("partyadd 89 1", 1.0)
    admin("entermapas 6 1", 10.0)
    tile5, elev5, owner5 = companion_row()
    players = player_rows()
    near = (tile5 is not None and 1 in players and players[1][1] == elev5
            and hex_distance(tile5, players[1][0]) <= 6)
    fixed("after a map change the companion stands beside the player it follows",
          near, "companion %s floor %s; players %s" % (tile5, elev5, players))

    # A trip that names its arrival tile, as an exit grid does (back to Arroyo, twelve
    # hexes from the map's own entrance), with nobody recorded as the companion's owner,
    # which is what every companion was after a server restart. The group is moved to the
    # named tile after the load placed it at the map's entrance; the companion used to be
    # left at the entrance ("NPCs are staying in the first map", issue 41).
    admin("partyadd 89 -1", 1.0)
    admin("entermapat 4 %d" % (start + 12), 10.0)
    tile7, elev7, _owner = companion_row()
    players = player_rows()
    with_group = (tile7 is not None and 0 in players and players[0][1] == elev7
                  and hex_distance(tile7, players[0][0]) <= 6)
    fixed("after a trip that names its arrival tile the companion stands with the group",
          with_group, "companion %s floor %s; players %s; the map's own entrance is %d"
          % (tile7, elev7, players, start))
    admin("partyadd 89 1", 1.0)
    _tile, _elev, owner5 = companion_row()

    # And it still follows them after the world is saved and the server started again.
    saved = admin("save 5", 3.0)
    shutdown()
    boot(None, load_slot=5)
    host, second = two_players()
    _tile, _elev, owner6 = companion_row()
    fixed("the save kept who the companion follows",
          owner5 == 1 and owner6 == 1, "before the save: slot %s; after the restart: slot %s (%s)"
          % (owner5, owner6, saved[:40]))
    shutdown()


MODBRAH = 20


def mover_rows(text):
    """net -> (first row, last row, steps) of every object that moved, off the MOVE trace."""
    rows = {}
    for net, src, dst in re.findall(r"\[evt\] MOVE\s+net=(\d+) (-?\d+)->(-?\d+)", text):
        first, _last, steps = rows.get(net, (int(src) // 200, 0, 0))
        rows[net] = (first, int(dst) // 200, steps + 1)
    return rows


def prove_dogs():
    # Issue 43: "Grisham's quest always fail ... Wild dogs are standing still in top of the
    # Brahmin Pasture map. After killing every one of the dogs and saving all brahmins
    # Grisham responds as if his herd was completely killed."
    #
    # The dogs' script homes in on a brahmin with the stock idiom: ask to run to its tile;
    # while NOT anim_busy the move was refused, so pull the destination a hex back toward
    # yourself and ask again. The server answered anim_busy with 0 always, so every ask
    # looked refused, the destination was walked back to the dog's own feet, and the dogs
    # never left the top of the map. The herd's fate is on a clock the map starts when the
    # party arrives (the brahmin are slaughtered when it runs out with dogs still alive),
    # which is how a party that found and killed the dogs too late still lost the herd.
    #
    # Here the host enters the pasture and waits. The ten dogs start on rows 38 to 43 and
    # the herd stands on rows 78 to 92.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    mark = len(logtext())
    admin("entermap %d" % MODBRAH, 8.0)
    arrived = len(host.events(EVENT_MAP_TRANSITION)) >= 1 and admin("gvar 116", 0.2).endswith("= 10")
    # The fight that starts when the dogs arrive waits on the host each round: end its turns.
    until = time.time() + 40
    ended = 0
    while time.time() < until:
        turns = turn_starts(host)
        if turns and turns[-1] == 1 and len(turns) != ended:
            ended = len(turns)
            host.send("cendturn", 0.3)
        time.sleep(0.3)
    rows = mover_rows(logtext()[mark:])
    dogs = {net: v for net, v in rows.items() if v[0] <= 45}
    reached = sum(1 for first, last, _steps in dogs.values() if last >= 70)
    fights = len(host.events(EVENT_COMBAT_ENTER))
    check("the host entered Grisham's pasture, ten dogs alive at the top of it", arrived,
          "dogs alive: %s" % admin("gvar 116", 0.2))
    fixed("the dogs ran down the map to the herd",
          reached >= 5, "%d objects moved off rows 38 to 45, %d of them to row 70 or beyond; steps %s"
          % (len(dogs), reached, sorted(v[2] for v in dogs.values())[-5:]))
    fixed("and attacked it: a fight started", fights >= 1, "%d fights" % fights)
    shutdown()


MODSHIT, MODMAIN = 22, 18
SHITTER_ROCKS_PID, SHITTER_ROCKS_TILE = 0x02000051, 19298
GVAR_MODOC_CAVE_ROCKS = 297


def rocks_standing_after_last_load(client):
    """The same question, asked only of the objects sent since the newest map change."""
    data = bytes(client.buf)
    rows = []
    if data[:4] != b"F2NS":
        return False
    pos = 10
    while pos + 18 <= len(data):
        length = struct.unpack_from("<I", data, pos + 8)[0]
        if pos + 18 + length > len(data):
            break
        payload = data[pos + 18:pos + 18 + length]
        pos += 18 + length
        ep = 0
        while ep + 4 <= len(payload):
            etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
            if etype == EVENT_MAP_TRANSITION:
                rows = []
            elif etype == EVENT_SNAPSHOT_OBJECT and elen >= 16:
                rows.append(struct.unpack_from("<iiii", payload, ep + 4))
            ep += 4 + elen
    return any(pid == SHITTER_ROCKS_PID and tile == SHITTER_ROCKS_TILE for _net, pid, tile, _elev in rows)


def prove_rocks():
    # Issue 45: "Cornelius watch is unobtainable. Use explosives to detonate methane
    # deposits in Modoc Bed & Breakfast caves. Expected: rubble blocking the way to
    # Cornelius watch is cleared. Actual: damage from explosion is applied to players, but
    # map didn't change and rubble was still blocking the way."
    #
    # The pile of rocks under the outhouse carries its own script. An explosion within
    # three hexes sets the quest flag and starts a chain of methane blasts through the
    # cave; the rocks themselves are only removed when the map is next ENTERED with the
    # flag set (vanilla: arm the charge, climb out, come back). Here the host arms a stick
    # of dynamite beside the rocks, walks out of the map before it goes off (leaving
    # detonates a ticking charge, as in vanilla), and comes back.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("entermap %d" % MODSHIT, 8.0)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    before = rocks_standing_after_last_load(host)
    admin("give %d" % DYNAMITE, 0.5)
    host.send("invdrop 999999 1", 1.0)  # refused: the refusal lists the pack with netIds
    packs = re.findall(r"no dude item netId=999999 ignored \(dude has:(.*)\)", logtext())
    charge = re.findall(r"\[net=(\d+) pid=%d " % DYNAMITE, packs[-1]) if packs else []
    admin("warp %d" % (SHITTER_ROCKS_TILE + 2 - at), 1.0)
    host.send("useitem_armexplosive %d 60" % DYNAMITE, 1.0)
    if charge:
        host.send("invdrop %s 1" % charge[0], 1.0)
    flag_before = admin("gvar %d" % GVAR_MODOC_CAVE_ROCKS, 0.2)
    check("the host stands by the rocks under the outhouse with an armed stick of dynamite on the ground",
          before and bool(charge) and "control invdrop pid=" in logtext() and flag_before.endswith("= 0"),
          "rocks in the snapshot %s; charge net %s; %s" % (before, charge[:1], flag_before))
    mark = len(logtext())
    admin("entermap %d" % MODMAIN, 8.0)
    blown = re.findall(r"\[explode\] center tile=(\d+)", logtext()[mark:])
    flag_after = admin("gvar %d" % GVAR_MODOC_CAVE_ROCKS, 0.2)
    check("leaving the map set the charge off beside the rocks, and the quest flag is set",
          len(blown) >= 1 and not flag_after.endswith("= 0"), "blasts at %s; %s" % (blown[:3], flag_after))
    admin("entermap %d" % MODSHIT, 8.0)
    fixed("back in the cave the rocks are gone", not rocks_standing_after_last_load(host),
          "rocks in the newest snapshot: %s" % rocks_standing_after_last_load(host))
    shutdown()


EVENT_OBJECT_DELTA = 6
LEATHER_ARMOR = 1


def body_art(client, net):
    """The body art number (the low 12 bits of the fid) in the newest fid streamed for `net`."""
    art = None
    for body in client.events(EVENT_OBJECT_DELTA):
        if len(body) >= 10:
            who, mask = struct.unpack_from("<iH", body, 0)
            if who == net and mask & 1:
                art = struct.unpack_from("<i", body, 6)[0] & 0xFFF
    return art


def pack_net(client, pid):
    """The netId of the player's stack of `pid`. An impossible drop is refused with the
    whole pack listed, netIds included."""
    client.send("invdrop 999999 1", 1.0)
    packs = re.findall(r"no dude item netId=999999 ignored \(dude has:(.*)\)", logtext())
    found = re.findall(r"\[net=(\d+) pid=%d " % pid, packs[-1]) if packs else []
    return int(found[0]) if found else None


def prove_armoroff():
    # Issue 28, second half: "Equipping and then unequipping any armor with a male
    # character will turn him into female vault suit model for other player's point of
    # view (tested with the other player being female if it matters). Putting armor back
    # will turn him into male again for everyone's point of view."
    #
    # It matters: the body a player goes back to when armor comes off was read from the
    # dude proto, and that proto is the host's. Here the host is the stock man and the
    # second player a woman (the reporter's pair, the other way round). She is handed a
    # leather armor, puts it on and takes it off: the body the server streams for her is
    # read off the wire each time.
    #
    # Then the same slot's other exit, found on the way: she puts the armor on again and
    # DROPS it while wearing it, and drops a spear while holding it, each with the one
    # `invdrop` the inventory screen sends for a slot. Both must land on the ground.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    second = Client("Sister")
    time.sleep(2.5)
    second.send("create 5 6 5 7 6 6 5 -1 -1 -1 -1 -1 1 30", 0.5)
    second.send("login Sister", 5.0)
    text = logtext()
    his = re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=-?\d+ elev=\d+ flags=\S+ fid=0x([0-9A-Fa-f]+)", text)
    hers = re.findall(r"\[create\] slot=1 .*?fid=0x([0-9A-Fa-f]+)", text)
    his = int(his[-1], 16) & 0xFFF if his else None
    hers = int(hers[-1], 16) & 0xFFF if hers else None
    her = net_of_slot(1)

    def hand_over(pid):
        """The operator gives the host one, the host drops it, she picks it up."""
        admin("give %d" % pid, 0.5)
        net = pack_net(host, pid)
        host.send("invdrop %s 1" % net, 1.5)
        second.send("get %s" % net, 4.0)
        return pack_net(second, pid)

    def armor_rows():
        return re.findall(r"\[armor\] (\w+) slot=1 worn pid=(-?\d+) ac=(-?\d+) body=(\d+)", logtext())

    held = hand_over(LEATHER_ARMOR)
    check("the host is a man, the second player a woman, in different bodies, and she holds a leather armor",
          hers is not None and his is not None and hers != his and held is not None,
          "body art: his %s, hers %s; the armor is net %s in her pack" % (his, hers, held))

    second.send("invwield %s 0" % held, 2.0)
    worn = body_art(host, her)
    check("she puts the armor on and everyone is sent a new body for her",
          worn is not None and worn not in (his, hers), "body art with the armor on: %s" % worn)
    second.send("invunwield 2", 2.0)
    off = body_art(host, her)
    fixed("she takes it off and is back in her own body, not the host's",
          off == hers, "body art with the armor off: %s (hers %s, his %s)" % (off, hers, his))

    second.send("invwield %s 0" % pack_net(second, LEATHER_ARMOR), 2.0)
    again = body_art(host, her)
    second.send("invdrop %s 1" % pack_net(second, LEATHER_ARMOR), 2.0)
    dropped = body_art(host, her)
    left = pack_net(second, LEATHER_ARMOR)
    check("she puts it on again", again == worn, "body art %s" % again)
    fixed("she drops it while wearing it: it leaves her pack and she is back in her own body",
          left is None and dropped == hers,
          "armor still in her pack: %s; body art after the drop: %s (hers %s, his %s)"
          % (left is not None, dropped, hers, his))
    if not expect_defect:
        rows = armor_rows()
        acs = [(verb, int(pid), int(ac)) for verb, pid, ac, _body in rows]
        base = [ac for verb, pid, ac in acs if pid == -1]
        on = [ac for verb, pid, ac in acs if pid == LEATHER_ARMOR]
        check("her armor class rose with the armor and is back where it was after both ways of taking it off",
              len(on) >= 2 and len(base) >= 2 and len(set(base)) == 1 and min(on) > base[0]
              and acs[-1][0] == "invdrop" and acs[-1][1] == -1,
              "armor verbs on her: %s" % ", ".join("%s worn %d ac %d" % row for row in acs))

    spear = hand_over(SPEAR)
    second.send("invwield %s 0" % spear, 2.0)
    in_hand = pack_net(second, SPEAR)
    second.send("invdrop %s 1" % in_hand, 2.0)
    gone = pack_net(second, SPEAR)
    check("she is handed a spear and holds it", spear is not None and in_hand is not None,
          "spear net %s, in her hand as net %s" % (spear, in_hand))
    fixed("she drops the spear out of her hand: it leaves her pack", in_hand is not None and gone is None,
          "spear still in her pack: %s" % (gone is not None))
    shutdown()


BESS_PID, BESS_TILE = 0x010000BF, 24482
SKILL_DOCTOR = 7
ANIM_STAND, ANIM_FALL_BACK_SF = 0, 48


def snapshot_rows(client):
    """(netId, pid, tile, elevation, fid) of every object in the newest snapshot."""
    data = bytes(client.buf)
    rows = []
    if data[:4] != b"F2NS":
        return rows
    pos = 10
    while pos + 18 <= len(data):
        length = struct.unpack_from("<I", data, pos + 8)[0]
        if pos + 18 + length > len(data):
            break
        payload = data[pos + 18:pos + 18 + length]
        pos += 18 + length
        ep = 0
        while ep + 4 <= len(payload):
            etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
            if etype == EVENT_MAP_TRANSITION:
                rows = []
            elif etype == EVENT_SNAPSHOT_OBJECT and elen >= 20:
                rows.append(struct.unpack_from("<iiiii", payload, ep + 4))
            ep += 4 + elen
    return rows


def last_fid(client, net, start):
    """The newest art streamed for `net`: its row in the newest snapshot, or a later delta."""
    fid = start
    for body in client.events(EVENT_OBJECT_DELTA):
        if len(body) >= 10:
            who, mask = struct.unpack_from("<iH", body, 0)
            if who == net and mask & 1:
                fid = struct.unpack_from("<i", body, 6)[0]
    return fid


def admin_lines(lines, wait=1.0):
    """Several operator lines on one connection (it is a line console, like telnet)."""
    s = socket.create_connection(("127.0.0.1", cmdport), timeout=5)
    s.sendall("".join(line + NL for line in lines).encode())
    s.settimeout(1.5)
    out = b""
    try:
        while True:
            chunk = s.recv(65536)
            if not chunk:
                break
            out += chunk
    except socket.timeout:
        pass
    s.close()
    time.sleep(wait)
    return out.decode(errors="replace")


def art_anim(fid):
    return (fid >> 16) & 0xFF


def prove_bess():
    # Issue 42: "Enter Modoc and approach brahmin Bess but don't use Doctor. Expected: Bess
    # lies on her side with injury to her leg. Actual: Bess stands as if she's healthy."
    #
    # Her script lays her down on every map entry with a sequence of registered
    # animations: hit, fall back, and the lying single frame. On the server an animation
    # is nothing, so the sequence left no trace and she stood. The server now settles the
    # pose a script's sequence ends on. Here the host enters Modoc and Bess's art is read
    # off the snapshot. Then the host, made a good doctor by the operator, heals her: the
    # script's own back-to-standing sequence must put her on her feet, and she must still
    # be on them in the next snapshot.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("entermap %d" % MODMAIN, 8.0)

    def bess():
        rows = [row for row in snapshot_rows(host) if row[1] == BESS_PID]
        return rows[0] if rows else None

    cow = bess()
    check("the host entered Modoc and Bess is there, where the map puts her",
          cow is not None and cow[2] == BESS_TILE, "Bess in the snapshot: %s" % (cow,))
    if cow is None:
        shutdown()
        return
    fixed("Bess lies on her side: her leg is broken and nobody has seen to it",
          art_anim(cow[4]) == ANIM_FALL_BACK_SF,
          "her art's animation is %d (0 stands, 48 lies on her back)" % art_anim(cow[4]))
    if expect_defect:  # an older server has her on her feet from the start: nothing more to show
        shutdown()
        return

    out = admin_lines(["sp 0 300"] + ["skillup 0 %d" % SKILL_DOCTOR] * 140, 1.0)
    doctor = re.findall(r"skill %d -> \S+ \(value (\d+)," % SKILL_DOCTOR, out)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("warp %d" % (BESS_TILE + 1 - at), 1.0)
    healed = False
    for _attempt in range(5):
        host.send("skill %d %d" % (cow[0], SKILL_DOCTOR), 3.0)
        healed = any("experience points" in text for text, _to, _channel in host.console())
        if healed:
            break
    up = last_fid(host, cow[0], cow[4])
    check("the host, a good doctor now, sets her leg and she gets up",
          healed and art_anim(up) == ANIM_STAND,
          "Doctor at %s%%; healed %s; her art's animation is now %d"
          % (doctor[-1] if doctor else "?", healed, art_anim(up)))
    admin("entermap %d" % MODBRAH, 8.0)
    admin("entermap %d" % MODMAIN, 8.0)
    again = bess()
    check("after leaving and coming back she is on her feet",
          again is not None and art_anim(again[4]) == ANIM_STAND,
          "Bess in the newest snapshot: %s" % (again,))
    shutdown()


EVENT_BARTER_STATE = 44
PISTOL_10MM = 8
DENBUS1 = 6
TUBBY = 47  # dtalk takes the script's index: scripts.lst line 48


def barter_state(client):
    """The newest trade state streamed: four lists of (pid, quantity, rounds loaded, ammo
    pid) in the order player's pack, merchant's pack, player's table, merchant's table.
    The last two fields are -1 where the stream does not say (an older server)."""
    bodies = client.events(EVENT_BARTER_STATE)
    if not bodies:
        return None
    body = bodies[-1]
    at = 0
    lists = []
    for _list in range(4):
        count = struct.unpack_from("<i", body, at)[0]
        at += 4
        rows = [list(struct.unpack_from("<ii", body, at + 8 * i)) + [-1, -1] for i in range(count)]
        at += 8 * count
        lists.append(rows)
    at += 12  # the two valuations and the last commit's result
    if len(body) >= at + 8 * sum(len(rows) for rows in lists):
        for rows in lists:
            for row in rows:
                row[2], row[3] = struct.unpack_from("<ii", body, at)
                at += 8
    return lists


def prove_bunload():
    # Issue 38, the server's half: "Try to unload trader guns from Barter window." Vanilla's
    # trade screen offers Unload on a loaded weapon in any of its four lists, and the
    # rounds go into the inventory the weapon lies in. The co-op trade is a stream of
    # (kind, count) rows and three move verbs, so there was nothing to ask with, and a
    # viewer could not even tell a loaded gun from an empty one.
    #
    # The host carries a loaded 10mm pistol into a trade with Tubby in the Den and asks
    # for it to be unloaded where it lies (`bunload <pid> <list>`, list 0 = the player's
    # pack). The next state must show the pistol empty and its rounds beside it. Then the
    # same for the first loaded weapon in the merchant's own stock, if he holds one.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("give %d" % PISTOL_10MM, 0.5)
    admin("entermap %d" % DENBUS1, 10.0)
    admin("movdone", 1.0)
    admin("dtalk %d" % TUBBY, 4.0)
    host.send("dbarter", 5.0)
    before = barter_state(host)
    mine = [row for row in (before[0] if before else []) if row[0] == PISTOL_10MM]
    check("the host carries a 10mm pistol into a trade with Tubby",
          before is not None and len(mine) == 1,
          "the pistol's row in the pack list: %s" % (mine[:1],))
    if before is None:
        shutdown()
        return
    fixed("the trade's stream says what a weapon is loaded with",
          len(mine) == 1 and mine[0][2] > 0, "pistol row (pid, count, rounds, ammo pid): %s" % (mine[:1],))
    loaded = mine[0][2] if mine else -1
    ammo_pid = mine[0][3] if mine else -1

    host.send("bunload %d 0" % PISTOL_10MM, 2.0)
    after = barter_state(host)
    pistol = [row for row in after[0] if row[0] == PISTOL_10MM]
    rounds = sum(row[1] for row in after[0] if row[0] == ammo_pid) if ammo_pid > 0 else 0
    fixed("asked to unload it where it lies, the pistol is empty and its rounds are in the pack beside it",
          len(pistol) == 1 and pistol[0][2] == 0 and loaded > 0 and rounds >= 1,
          "pistol row now %s; %d stack(s) of ammo pid %d in the pack" % (pistol[:1], rounds, ammo_pid))

    stock = [row for row in after[1] if row[2] > 0]
    if expect_defect or not stock:
        if not expect_defect:
            check("(Tubby holds no loaded weapon in this world: the merchant's list was not exercised)", True,
                  "%d rows in his stock" % len(after[1]))
        host.send("bdone", 1.0)
        host.send("dend", 1.0)
        shutdown()
        return
    gun, held, in_gun, gun_ammo = stock[0]
    loose_before = sum(row[1] for row in after[1] if row[0] == gun_ammo)
    host.send("bunload %d 1" % gun, 2.0)
    final = barter_state(host)
    still = [row for row in final[1] if row[0] == gun and row[2] == in_gun]
    emptied = [row for row in final[1] if row[0] == gun and row[2] == 0]
    loose_after = sum(row[1] for row in final[1] if row[0] == gun_ammo)
    check("the same on the merchant's side: one of his loaded weapons is empty and the rounds are in HIS stock",
          len(emptied) >= 1 and loose_after > loose_before
          and sum(row[1] for row in still) == held - 1,
          "weapon pid %d (%d held, %d rounds each): %d still loaded, %d empty; his loose ammo %d -> %d stacks"
          % (gun, held, in_gun, sum(row[1] for row in still), sum(row[1] for row in emptied), loose_before, loose_after))
    host.send("bdone", 1.0)
    host.send("dend", 1.0)
    shutdown()


EVENT_PRES_SEQ = 31
ORPHAN_PIDS = (0x01000032, 0x01000033)
STIMPAK, AMMO_10MM = 40, 29
ANIM_MAGIC_HANDS_MIDDLE = 11
SKILL_STEAL = 10


def gestures(client, start=0):
    """Every recorded sequence streamed since `start` that is one animation and nothing
    else, as (object netId, animation, reversed). The event is: actor netId, the stream's
    version (a byte), its op count (u16), then the ops; begin = 1 + flags, animate = 5
    (reversed 6) + object, animation, delay, end = 2."""
    found = []
    for body in client.events(EVENT_PRES_SEQ)[start:]:
        if (len(body) == 7 + 5 + 13 + 1 and struct.unpack_from("<H", body, 5)[0] == 3
                and body[7] == 1 and body[12] in (5, 6) and body[25] == 2):
            ref, anim, _delay = struct.unpack_from("<iii", body, 13)
            found.append((ref, anim, body[12] == 6))
    return found


def prove_gestures():
    # Issue 40: "Enemy uses item in fight - Jet, Stimpak. Expected: Animation for use is
    # visible. Actual: No animation at all. Only indication of used item is log window. The
    # same goes for stealing kids in Den, no indication for their stealing attempts."
    #
    # On the server an animation is nothing unless a record section is open to catch it.
    # Neither the combat AI's item gesture nor anything a script animates opened one, so
    # none of it was ever sent. Both are read off the wire here: a recorded sequence that
    # is a single animation of the critter in question.
    #
    # First the Den's orphans. One within a hex of a player it can see picks their pocket
    # (their script's Attempted_Theft): anim() raises its hands (animation 11), and
    # animate_stand_obj stands it again (animation 0), whether or not anything was taken.
    # The host is put beside each orphan in turn, on each side of it, until one tries.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    tried = None
    count = 0
    for index in range(4):
        # The map is entered afresh for each orphan: the snapshot then says where it
        # stands (they wander), and the host is back at the entrance, whose tile the
        # server logs with every baseline.
        admin("entermap %d" % DENBUS1, 9.0)
        admin("movdone", 1.0)
        orphans = sorted(row for row in snapshot_rows(host) if row[1] in ORPHAN_PIDS)
        count = max(count, len(orphans))
        if index >= len(orphans):
            break
        net, _pid, tile, _elev, _fid = orphans[len(orphans) - 1 - index]
        at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
        seen = len(host.events(EVENT_PRES_SEQ))
        for step in (1, -1, 200, -200):
            admin("warp %d" % (tile + step - at), 0.2)
            at = tile + step
            for _wait in range(5):
                time.sleep(1.0)
                anims = [anim for body in host.events(EVENT_PRES_SEQ)[seen:]
                         for ref, anim in sequence_animations(body) if ref == net]
                if anims and anims[-1] == 0:
                    tried = (net, anims)
                    break
            if tried:
                break
        if tried:
            break
    check("the host reached the Den and stood beside its orphans", count >= 2,
          "%d orphans in the snapshot" % count)
    fixed("an orphan's attempt on the host's pocket is sent to the players as that orphan's own animations: hands raised, then standing again",
          tried is not None and tried[1][:2] == [ANIM_MAGIC_HANDS_MIDDLE, 0],
          "orphan net %s: animations recorded for it, in order: %s" % (tried[0] if tried else None, tried[1] if tried else None))
    shutdown()

    # Then the fight. An empty 10mm pistol lies on the ground between the host and a
    # raider with nothing in its hands. The combat AI has the raider fetch the weapon,
    # find it dry with no rounds to be had, and put it away again: "out of ammo", which
    # goes through the AI's one item gesture, hands raised (animation 11), the same one a
    # stimpak, a dose of Jet or a reload uses.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("xp 0 30000", 1.0)  # a few levels of hit points
    admin("give %d" % PISTOL_10MM, 0.3)
    admin("unload %d" % PISTOL_10MM, 0.5)
    pistol = pack_net(host, PISTOL_10MM)
    host.send("invdrop %s 1" % pistol, 1.5)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    out = admin("spawn %s 1 %d" % (RAIDER, start + 2), 1.5)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454", logtext()[mark:])
    raider = int(spawned[-1]) if spawned else -1
    seen = len(host.events(EVENT_PRES_SEQ))
    admin("aggro 1", 2.0)
    hands = []
    for _round in range(8):
        wait_for_turn_of(host, 0, {})
        hands = [g for g in gestures(host, seen) if g[0] == raider and g[1] == ANIM_MAGIC_HANDS_MIDDLE]
        if hands or len(host.events(EVENT_COMBAT_EXIT)) > 0:
            break
        host.send("cendturn", 1.0)
    lines = [text for text, _to, _channel in host.console()
             if text.startswith("Raider ") and "attacks" not in text and "missed" not in text and " hit " not in text]
    check("an empty pistol lay by the host, and a raider with empty hands was set on the host",
          raider > 0 and pistol is not None and "control invdrop pid=%d" % PISTOL_10MM in logtext(),
          "raider net %d; pistol net %s; %s" % (raider, pistol, out[:40]))
    fixed("the raider's handling of the dry pistol is sent to the players as its raised-hands animation",
          len(hands) >= 1,
          "%d such sequences for the raider; what the log said it did: %s" % (len(hands), lines[:3]))
    shutdown()


PRES_OP_SIZE = {1: 4, 2: 0, 3: 4, 4: 28, 5: 12, 6: 12, 7: 12, 8: 12, 9: 4, 10: 12, 11: 8, 12: 12, 13: 20, 14: 20,
                16: 16, 17: 12, 18: 8, 19: 9, 20: 28, 21: 24}
DAM_KNOCKED_OUT, DAM_KNOCKED_DOWN, DAM_DEAD = 0x01, 0x02, 0x80
ANIM_FALL_BACK_BLOOD, ANIM_FALL_FRONT_BLOOD = 34, 35
HIT_LOCATION_RIGHT_LEG = 4


def delta_fields(body):
    """netId and the scalar fields of an object delta (art, facing, flags, hit points,
    radiation, poison, action points, combat results), by name."""
    net, mask = struct.unpack_from("<iH", body, 0)
    at = 6
    fields = {}
    for bit, name in ((1, "fid"), (2, "rot"), (4, "flags"), (8, "hp"), (16, "rad"), (32, "poison"), (64, "ap"),
                      (128, "results")):
        if mask & bit:
            fields[name] = struct.unpack_from("<i", body, at)[0]
            at += 4
    return net, fields


def sequence_animations(body):
    """(object netId, animation) of every animate op in one recorded sequence, in order.
    Ops are a byte and fixed arguments, except the sound (15): object, a counted string,
    delay."""
    at = 7
    found = []
    while at < len(body):
        op = body[at]
        at += 1
        if op == 15:
            at += 4 + 2 + struct.unpack_from("<H", body, at + 4)[0] + 4
            continue
        size = PRES_OP_SIZE.get(op)
        if size is None:
            break
        if op in (5, 6):
            ref, anim, _delay = struct.unpack_from("<iii", body, at)
            found.append((ref, anim))
        at += size
    return found


def prove_pronekill():
    # Issue 39: "Every killed enemy leaves visible blood pool after finishing blow. Actual:
    # Sometimes killed enemy don't bleed at all. It is rare, but can be spotted sometimes."
    #
    # The blood is an animation, chosen by the fall the critter is lying in, and an enemy
    # killed where it LIES gets only that (it does not fall again). The server read the
    # fall off the critter's art, and on the server a knocked-down critter keeps its
    # standing art: no fall, no blood, and no lying art for the corpse either, which was
    # left a flattened standing critter in every snapshot after.
    #
    # The host knocks a raider down (a forced critical, aimed at the leg, as often as it
    # takes) and the operator kills it where it lies. What is shown, and the art the
    # corpse is given, are read off the wire.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("xp 0 60000", 1.0)  # hit points to stand a few rounds
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    out = admin("spawn %s 1 %d" % (RAIDER, start + 1), 1.0)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454", logtext()[mark:])
    raider = int(spawned[-1]) if spawned else -1
    admin("aggro 1", 3.0)

    def results_since(count):
        return [f["results"] for body in host.events(EVENT_OBJECT_DELTA)[count:]
                for net, f in [delta_fields(body)] if net == raider and "results" in f]

    state = 0
    for _attempt in range(14):
        seen = len(host.events(EVENT_OBJECT_DELTA))
        admin("crithit 0", 0.1)
        host.send("cattack %d -1 %d" % (raider, HIT_LOCATION_RIGHT_LEG), 2.0)
        got = results_since(seen)
        if got:
            state = got[-1]
        if state & (DAM_DEAD | DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN):
            break
        host.send("cendturn", 0.5)
        wait_for_turn_of(host, 0, {})
    down = bool(state & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) and not state & DAM_DEAD
    check("a raider was knocked down by the host's blow and lay there alive",
          raider > 0 and down, "raider net %d; its combat results after the blow: 0x%X; %s" % (raider, state, out[:36]))

    seqs = len(host.events(EVENT_PRES_SEQ))
    deltas = len(host.events(EVENT_OBJECT_DELTA))
    admin("cdamage 999", 3.0)
    shown = [anim for body in host.events(EVENT_PRES_SEQ)[seqs:] for ref, anim in sequence_animations(body) if ref == raider]
    after = [f for body in host.events(EVENT_OBJECT_DELTA)[deltas:] for net, f in [delta_fields(body)] if net == raider]
    died = any(f.get("results", 0) & DAM_DEAD for f in after)
    arts = [(f["fid"] >> 16) & 0xFF for f in after if "fid" in f]
    check("the operator killed it where it lay", died, "deltas for the raider after the kill: %d" % len(after))
    fixed("the kill is shown with the blood of a critter lying down",
          len(shown) == 1 and shown[0] in (ANIM_FALL_BACK_BLOOD, ANIM_FALL_FRONT_BLOOD),
          "animations recorded for the raider in the kill: %s (34 and 35 are the blood under a body on its back, its front)" % shown)
    fixed("the corpse is given a lying art, in its blood, the same way up",
          len(arts) >= 1 and len(shown) == 1 and arts[-1] == shown[0] + 28,
          "art animation streamed for the corpse: %s (62 and 63 are the single frames of 34 and 35)" % arts[-1:])
    shutdown()


SKILL_FIRST_AID = 6
TAXED = ("You've taxed your ability", "You're too tired", "The strain might kill you")


def raise_skill(client, slot, skill):
    """Ninety-nine points into one skill, through the player's own sheet."""
    admin("sp %d 99" % slot, 0.5)
    client.send("sheetopen", 0.3)
    for _ in range(99):
        client.send("skillup %d" % skill, 0.02)
    client.send("sheetclose", 1.0)


def first_aid(client, net, tries):
    """The player uses First Aid on its own character until the game refuses, `tries`
    times at most. What its own message log said each time: 'healed', 'failed' (the roll
    missed, which does not count against the day), 'taxed' (the day's uses are spent) or
    '?'."""
    said = []
    for _ in range(tries):
        before = len(client.console())
        client.send("skill %d %d" % (net, SKILL_FIRST_AID), 2.5)
        lines = [text for text, addr, _channel in client.console()[before:] if addr == net]
        if any(text.startswith(TAXED) for text in lines):
            said.append("taxed")
            break
        if any(text.startswith("You heal ") for text in lines):
            said.append("healed")
        elif any("fail to do any healing" in text for text in lines):
            said.append("failed")
        else:
            said.append("?")
    return said


def prove_healcap():
    # Issue 59: "Current behaviour: Only 3 succesful First aid / Doctor use is allowed for
    # the entire party a day. Expected behaviour: Daily succesful First aid / Doctor limit
    # should be 3 per individual player."
    #
    # The original keeps one table of the day's uses, for its one player. Every player's
    # use was written to it. Each extra player has a table of its own now, saved in its
    # own section at the end of the save.
    #
    # Two players, both hurt and both good at First Aid. The host heals itself until the
    # game says it has done enough for one day. The second player must then still be
    # able to; it goes on until it is refused too, the world is saved, the server is
    # started again, and it must still be refused (the day is not over).
    boot("arvillag.map")
    host, second = two_players()
    host_net, second_net = net_of_slot(0), net_of_slot(1)
    for slot in (0, 1):
        admin("xp %d 30000" % slot, 0.5)
    raise_skill(host, 0, SKILL_FIRST_AID)
    raise_skill(second, 1, SKILL_FIRST_AID)
    admin("hurt 40", 0.5)
    admin("kill 1", 1.5)
    admin("revive 1", 1.5)
    mine = first_aid(host, host_net, 12)
    check("two hurt players; the host healed itself three times and was then told it had done enough for the day",
          host_net is not None and second_net is not None and mine.count("healed") == 3 and mine[-1] == "taxed",
          "the host's tries: %s" % " ".join(mine))
    theirs = first_aid(second, second_net, 12)
    fixed("the second player can still use First Aid, three times of its own",
          theirs.count("healed") == 3 and theirs[-1] == "taxed",
          "the second player's tries: %s" % " ".join(theirs))
    if expect_defect:
        shutdown()
        return
    saved = admin("save 5", 3.0)
    shutdown()
    boot(None, load_slot=5)
    host, second = two_players()
    host_net, second_net = net_of_slot(0), net_of_slot(1)
    after = first_aid(second, second_net, 2)
    fixed("a save and a restart keep the second player's count: it is still refused that day",
          after == ["taxed"], "after the restart: %s (%s)" % (" ".join(after), saved[:40]))
    shutdown()


ARCAVES = 3
# The first spear trap of the Temple of Trials: the floor trigger of script ATSrTrp0, on
# the Temple's second level. Its spear starts seven hexes away, at tile 28492, and flies
# to the walker (a hit) or three hexes past (a miss).
SPEAR_TRAP_TILE, SPEAR_TRAP_FLOOR, SPEAR_PID = 28499, 1, 0x05000007
ANIM_DODGE, ANIM_HIT_FROM_FRONT, ANIM_HIT_FROM_BACK = 13, 14, 15


def prove_trap():
    # Issue 55: "1.4.2: In Arroyo temple, setting off a trap will force character into an
    # uninterruptable 10+ dodge loop. It was not present in prior versions."
    #
    # The trap's script moves its spear one hex at a time, all in one run, and at every hex
    # calls anim() on whoever stepped on it: a dodge if the spear is going to miss, a flinch
    # if it hits. The real engine plays the first and refuses the rest, because the walker
    # is still inside the first. On the server an animation is nothing, so nothing was ever
    # "still inside" one, and since v1.4.2 (which made anim() something the players are
    # shown) every call went out: a viewer played them one after another.
    #
    # The host is put on the Temple's second level, a hex from the trap, and walks onto it.
    # What the wire then carries for the host is counted.
    boot("arcaves.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    host_net = net_of_slot(0)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("elevate 0 %d" % SPEAR_TRAP_FLOOR, 2.0)
    admin("warp %d" % (SPEAR_TRAP_TILE + 1 - at), 1.5)
    seen = len(host.events(EVENT_PRES_SEQ))
    mark = len(logtext())
    host.send("mv %d 0" % SPEAR_TRAP_TILE, 8.0)
    text = logtext()[mark:]
    spears = re.findall(r"\[evt\] SPAWN\s+net=\d+ pid=%d\b" % SPEAR_PID, text)
    reactions = [anim for body in host.events(EVENT_PRES_SEQ)[seen:] for ref, anim in sequence_animations(body)
                 if ref == host_net and anim in (ANIM_DODGE, ANIM_HIT_FROM_FRONT, ANIM_HIT_FROM_BACK)]
    refused = len(re.findall(r"\[gesture\] net=%d pid=\S+ anim \d+ not sent" % host_net, text))
    check("the host walked onto the Temple's first spear trap and set it off",
          host_net is not None and len(spears) >= 1,
          "host net %s, on tile %d before the walk; spears thrown: %d" % (host_net, SPEAR_TRAP_TILE + 1, len(spears)))
    fixed("the walker's reaction to the spear is sent to the players once",
          len(reactions) == 1,
          "reactions sent for the host: %s (13 = dodge, 14 and 15 = flinch); the script's other calls, not sent: %d"
          % (reactions, refused))
    shutdown()


def fid_now(client, net):
    """The art the stream holds for `net` now: its row in the newest snapshot, or a delta
    that came after it. None if the newest snapshot does not have it."""
    data = bytes(client.buf)
    fid = None
    if data[:4] != b"F2NS":
        return fid
    pos = 10
    while pos + 18 <= len(data):
        length = struct.unpack_from("<I", data, pos + 8)[0]
        if pos + 18 + length > len(data):
            break
        payload = data[pos + 18:pos + 18 + length]
        pos += 18 + length
        ep = 0
        while ep + 4 <= len(payload):
            etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
            if etype == EVENT_MAP_TRANSITION:
                fid = None
            elif etype == EVENT_SNAPSHOT_OBJECT and elen >= 20:
                row = struct.unpack_from("<iiiii", payload, ep + 4)
                if row[0] == net:
                    fid = row[4]
            elif etype == EVENT_OBJECT_DELTA and elen >= 10:
                who, mask = struct.unpack_from("<iH", payload, ep + 4)
                if who == net and mask & 1:
                    fid = struct.unpack_from("<i", payload, ep + 10)[0]
            ep += 4 + elen
    return fid


def prove_deadentry():
    # Pull request 73: "A player who died during world map travel could appear standing
    # after the party entered a new map, even though the game still treated them as dead."
    #
    # Entering a map stands every player's character up, to clear whatever pose it was in
    # when the party left. That included a corpse. Two players; the second is killed, the
    # party goes to another map, and the art the new map's snapshot gives the dead player
    # is read off the wire: it must still be a body on the ground. Revived, it must stand.
    boot("arvillag.map")
    host, second = two_players()
    admin("kill 1", 2.0)
    before = fid_now(host, net_of_slot(1))
    admin("entermap %d" % DENBUS1, 9.0)
    admin("movdone", 1.0)
    net = net_of_slot(1)
    after = fid_now(host, net)
    check("the second player lay dead when the party left the map",
          before is not None and art_anim(before) >= 20, "art animation %s" % (None if before is None else art_anim(before)))
    fixed("on the new map the dead player is still a body on the ground",
          after is not None and art_anim(after) >= 48,
          "art animation in the new map's snapshot: %s (0 is standing, 48 and up are bodies)"
          % (None if after is None else art_anim(after)))
    out = admin("revive 1", 2.5)
    stood = fid_now(host, net)
    check("revived there, the player stands again",
          stood is not None and art_anim(stood) == 0, "art animation %s; %s" % (None if stood is None else art_anim(stood), out[:40]))
    shutdown()


def prove_vaultsuit():
    # Pull request 72: "When a non-host player left the Temple of Trials, the host could
    # keep the tribal appearance instead of switching to the vault suit."
    #
    # The suit comes with the first map after the Temple: the game dresses "the player"
    # when that map loads. A map change asked for by another player loads under that
    # player's name, so the game dressed the one who asked, and the pass that then dresses
    # the others started at the second player. Nobody dressed the host.
    #
    # Two players in the Temple; the SECOND asks for the village (`entermapas`, which is a
    # script's load_map under that player). Both must arrive in the vault suit.
    boot("arcaves.map")
    host, second = two_players()
    tribal = [fid_now(host, net_of_slot(slot)) for slot in (0, 1)]
    admin("entermapas %d 1" % ARVILLAG, 3.0)
    for _ in range(6):
        admin("movdone", 1.5)
    suits = [fid_now(host, net_of_slot(slot)) for slot in (0, 1)]
    arts = lambda fids: [None if fid is None else fid & 0xFFF for fid in fids]
    check("two players stood in the Temple in their tribal clothes, and the second asked for the village",
          None not in tribal and None not in suits and "entermapas" in logtext(),
          "body art in the Temple %s, in the village %s" % (arts(tribal), arts(suits)))
    fixed("the host arrives in the vault suit, like the player who asked",
          None not in tribal and None not in suits and arts(suits)[0] != arts(tribal)[0] and arts(suits)[0] == arts(suits)[1],
          "host %s -> %s, second player %s -> %s" % (arts(tribal)[0], arts(suits)[0], arts(tribal)[1], arts(suits)[1]))
    shutdown()


GAMMOVIE = 149
HORRIGAN_PID = 0x01000120


def prove_horrigan():
    # Issue 48: "Encounter Frank Horrigan killing family during traveling. ... Few frames
    # of the event are visible for some players, but mostly players are stuck at map view
    # and have to wait for the event to end."
    #
    # The scene is forced on the party's first trip after day 35. The original loads its
    # map from inside the travel step. On the server the world map is a session of its
    # own that owns map loading, and that load from inside it left the session running
    # with no map staged: the players sat on a world map that took no clicks. The scene's
    # map is staged like a random encounter's now, and the session ends and loads it.
    #
    # The calendar is moved past day 35, the world map is opened and the host sets off.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("timeskip 43200", 2.0)
    admin("timeskip 10080", 2.0)
    mark = len(logtext())
    admin("entermap 0", 5.0)  # map 0 in a transition is the world map
    host.send("wmmove 320 122", 1.0)
    entered = []
    until = time.time() + 45
    while time.time() < until and GAMMOVIE not in entered:
        entered = [int(n) for n in re.findall(r"\[wmsrv\] entered map=(\d+)", logtext()[mark:])]
        time.sleep(0.5)
    check("after day 35 the host opened the world map and set off",
          "control wmmove 320 122" in logtext()[mark:], "maps entered since: %s" % entered)
    fixed("the party is taken to the scene's map", GAMMOVIE in entered, "maps entered: %s" % entered)
    # The scene plays itself out: Horrigan and his two soldiers shoot the family and walk
    # off. The party is left standing on that map, as in the original (the way out is its
    # exit grid), and must be free to move there.
    gone = False
    until = time.time() + 40
    while time.time() < until and not gone:
        gone = re.search(r"DESTROY net=\d+ pid=%d" % HORRIGAN_PID, logtext()[mark:]) is not None
        time.sleep(1.0)
    time.sleep(3.0)
    host_net = net_of_slot(0)
    at = int(re.findall(r"\[wmsrv\] entered map=%d elev=\d+ dudeTile=(-?\d+)" % GAMMOVIE, logtext())[-1]) if GAMMOVIE in entered else -1
    steps = lambda: len(re.findall(r"\[evt\] MOVE    net=%s " % host_net, logtext()[mark:]))
    before = steps()
    for delta in (3, -3, 203, -203):
        host.send("mv %d 0" % (at + delta), 3.0)
        if steps() > before:
            break
    if not expect_defect:
        check("Horrigan leaves when the scene is over, and the party is free to move on that map",
              gone and steps() > before,
              "Horrigan gone: %s; steps the host took afterwards: %d" % (gone, steps() - before))
    shutdown()


NEWR1 = 54
EVENT_DIALOG_END = 33
GVAR_NEW_RENO_STOLEN_CAR = 348
CAR_SPOT_TILE = 25321  # Virgin Street: the floor triggers ntCar1 (11 hexes) and ntCar2 (6) sit here


def car_spot_talk(answer):
    """A fresh world with the car stolen; the SECOND player walks onto its parking spot
    and answers the conversation the spot opens. Returns what was seen."""
    boot("arvillag.map")
    host, second = two_players()
    admin("gvar %d 1" % GVAR_NEW_RENO_STOLEN_CAR, 0.5)
    admin("stat 1 pe 8", 0.5)  # the script wants Perception above 6, or a Lockpick roll
    admin("entermap %d" % NEWR1, 10.0)  # Virgin Street, by its own entrance
    admin("movdone", 1.0)
    second_net = net_of_slot(1)
    nodes_before = len(dialog_nodes(second))
    ends_before = len(second.events(EVENT_DIALOG_END))
    second.send("mv %d 0" % (CAR_SPOT_TILE + 1), 1.0)  # the hex beside the spot: about twenty steps
    until = time.time() + 20
    while time.time() < until and len(dialog_nodes(second)) == nodes_before:
        time.sleep(0.5)
    time.sleep(1.0)
    nodes = dialog_nodes(second)[nodes_before:]
    node = nodes[-1] if nodes else None
    clock = second.sim_times()[-1] if second.sim_times() else 0
    mark = len(logtext())
    maps_before = len(second.events(EVENT_MAP_TRANSITION))
    if node is not None:
        second.send("dsay %d" % answer, 4.0)
    time.sleep(3.0)
    text = logtext()[mark:]
    seen = {
        "second": second_net,
        "node": node,
        "ended": len(second.events(EVENT_DIALOG_END)) > ends_before,
        "ran on": (second.sim_times()[-1] if second.sim_times() else 0) > clock,
        "dropped": "dropped" in text and "dsay" in text,
        "maps": re.findall(r"\[wmsrv\] entered map=(\d+)|mapLoad[^\n]*?(\d+)", text),
        "maps before": maps_before,
    }
    return host, second, seen


def prove_cartracks():
    # Issue 53: "Dialog box for stolen car makes black screen. ... Whichever dialog option
    # is selected the screen goes black and nothing else happens, it is locked and only
    # Alt + F4 seem to work."
    #
    # The car's parking spot in New Reno is a floor trigger that opens a conversation by
    # itself when a player with good eyes walks onto it. The page names that player as the
    # one being asked. The server decided who may answer from a note only the talk and
    # use verbs leave, found none, and fell back to "the host": the player who was shown
    # the two lines was refused, the host was shown none, and the server waited on the
    # page with the whole world stopped behind it.
    #
    # The second player walks onto the spot and picks "leave it" (the second line): the
    # conversation must end and the world must run on. Then, in a fresh world, the first
    # line: the party must be taken to another map (the chop shop).
    host, second, seen = car_spot_talk(1)
    node = seen["node"]
    check("the car is stolen, and the second player walking onto its parking spot is asked what to do",
          node is not None and node[1] == seen["second"] and len(node[3]) == 2,
          "page for net %s with %d lines: %r" % (node[1] if node else None, len(node[3]) if node else 0,
                                                 node[3] if node else None))
    fixed("picking \"leave it\" ends the conversation and the world runs on",
          seen["ended"] and seen["ran on"],
          "conversation ended: %s; the server's clock moved on: %s; the answer was dropped: %s"
          % (seen["ended"], seen["ran on"], seen["dropped"]))
    shutdown()
    if expect_defect:
        return
    host, second, seen2 = car_spot_talk(0)
    time.sleep(8.0)
    admin("movdone", 1.0)
    after = len(second.events(EVENT_MAP_TRANSITION))
    check("picking \"follow the tracks\" takes the party to another map",
          seen2["node"] is not None and seen2["ended"] and after > seen2["maps before"],
          "conversation ended: %s; map changes the second player had seen before the answer: %d, after it: %d"
          % (seen2["ended"], seen2["maps before"], after))
    shutdown()


def prove_rotkeys():
    # Pull request 65 gives the < and > keys back. The server's `rot` verb turned the
    # character one step clockwise whatever it was sent; it takes a direction now, and a
    # bare `rot` (what an older game sends) still turns clockwise.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    net = net_of_slot(0)
    faced = []
    for line in ("rot 1", "rot -1", "rot -1", "rot"):
        seen = len(host.events(EVENT_OBJECT_DELTA))
        host.send(line, 1.5)
        rots = [fields["rot"] for body in host.events(EVENT_OBJECT_DELTA)[seen:]
                for who, fields in [delta_fields(body)] if who == net and "rot" in fields]
        faced.append(rots[-1] if rots else None)
    a, b, c, d = faced
    check("the host turned four times and the server said which way it faced each time",
          None not in faced, "facing after `rot 1`, `rot -1`, `rot -1`, `rot`: %s" % faced)
    fixed("`rot -1` turns the other way, and a bare `rot` still turns clockwise",
          None not in faced and b == (a - 1) % 6 and c == (b - 1) % 6 and d == (c + 1) % 6,
          "facings %s (of six, clockwise is +1)" % faced)
    shutdown()


TORN_PAPERS = (450, 451, 452)
PASSWORD_PAPER = 453
BEER = 124
GVAR_ALCOHOL_ADDICT = 26
GVAR_ENCLAVE_SENT = 730
MAP_ENCLAVE_ENCOUNTER = 161


def special_of(slot):
    return dict((name, int(base)) for name, base in re.findall(r"(\w\w)  base (-?\d+), current", admin("stat %d" % slot, 0.3)))


def prove_modscripts():
    # Not a reported issue: sfall's global scripts (a mod's scripts\\gl_*.int) are run by the
    # game's main loop and by its world map loop, and the server has neither. A new world
    # never started them, and nothing ran them again after that. The Restoration Project
    # needs them for one of its quests and for two encounters. Needs a game folder with
    # that mod in it.
    #
    # Three torn papers make a password: the script looks through dude_obj's pockets, and
    # here it is the second player who has them. Then the Enclave's patrol, which the other
    # script forces on the party's next trip.
    boot("arvillag.map")
    started = re.search(r"f2_server: (\d+) of the mods' always-running scripts started", logtext())
    fixed("a new world starts the mod's always-running scripts", started is not None,
          started.group(0) if started else "no line in the log")
    host, second = two_players()
    for pid in TORN_PAPERS:
        admin("giveto 1 %d" % pid, 0.1)
    made = None
    until = time.time() + 45
    while time.time() < until and made is None:
        made = re.search(r"pid=%d\b[^\n]*" % PASSWORD_PAPER, logtext())
        time.sleep(0.5)
    mark = len(logtext())
    second.send("useitem %d" % PASSWORD_PAPER, 1.0)
    host.send("useitem %d" % PASSWORD_PAPER, 1.0)
    said = [t for t, _a, _c in second.console()]
    fixed("the second player's three torn papers became the password",
          any("password" in t.lower() for t in said) or made is not None,
          "their console: %s; log: %s" % (said[-4:], [l[:120] for l in logtext()[mark:].splitlines() if "useitem" in l][:3]))

    admin("gvar %d 1" % GVAR_ENCLAVE_SENT, 0.5)
    mark = len(logtext())
    admin("entermap 0", 5.0)  # map 0 in a transition is the world map
    host.send("wmmove 320 122", 1.0)
    entered = []
    until = time.time() + 40
    while time.time() < until and not entered:
        entered = [int(n) for n in re.findall(r"\[wmsrv\] entered map=(\d+)", logtext()[mark:])]
        time.sleep(0.5)
    fixed("the encounter a script forces is met, and takes the party to its map",
          entered == [MAP_ENCLAVE_ENCOUNTER], "maps entered: %s" % entered)
    shutdown()


def prove_moddrink():
    # The Restoration Project's alcohol addiction takes a point of Agility and of Charisma
    # from the player who drank and gives them back after a week. The script says dude_obj
    # both times. With the host as dude_obj the second time, the drinker lost the points for
    # good and the host was given two it never lost. The world is saved and loaded between.
    boot("arvillag.map")
    host, second = two_players()
    before = special_of(0), special_of(1)
    admin(NL.join(["giveto 1 %d" % BEER] * 60), 1.0)
    addicted = False
    for _drink in range(60):
        second.send("useitem %d" % BEER, 0.25)
        if _drink % 6 == 5:
            # The addiction is the drinker's own (pull request 93), and the server's
            # variable says what the host has: ask what it did to the drinker.
            addicted = special_of(1) != before[1]
            if addicted:
                break
    during = special_of(0), special_of(1)
    check("the second player drank until addicted", addicted, "after %d beers" % (_drink + 1))
    lost = lambda a, b: {name: b[name] - a[name] for name in a if b.get(name) != a[name]}
    check("the addiction took a point of Agility and Charisma from the drinker alone",
          lost(before[0], during[0]) == {} and lost(before[1], during[1]) == {"ch": -1, "ag": -1},
          "host %s, drinker %s" % (lost(before[0], during[0]), lost(before[1], during[1])))
    fixed("the host is not addicted by what the second player drank",
          "= 0" in admin("gvar %d" % GVAR_ALCOHOL_ADDICT, 0.1))
    saved = admin("save 5", 3.0)
    shutdown()
    boot(None, load_slot=5)
    host, second = two_players()
    loaded = special_of(0), special_of(1)
    check("the loaded world still has the drinker addicted and the host not", loaded == during,
          "host %s, drinker %s" % (lost(before[0], loaded[0]), lost(before[1], loaded[1])))
    admin("timeskip 11520", 2.0)
    cured = False
    until = time.time() + 20
    while time.time() < until and not cured:
        cured = special_of(1) == before[1]
        time.sleep(0.2)
    after = special_of(0), special_of(1)
    fixed("a week later, in the loaded world, the drinker has them back and the host is as before",
          cured and after == before,
          "cured %s; since the start: host %s, drinker %s; %s" % (cured, lost(before[0], after[0]), lost(before[1], after[1]), saved.strip()[:60]))
    shutdown()


def prove_drugdeath():
    # A player who died while a drug worked, and was brought back, kept what it had done to
    # them for good: death dropped the timers that would have taken it off again.
    BUFFOUT, MENTATS = 87, 53

    def now(slot):
        return dict((name, int(value)) for name, value in re.findall(r"(\w\w)  base -?\d+, current (-?\d+)", admin("stat %d" % slot, 0.3)))

    boot("arcaves.map")  # no villagers to take offence
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("place 1 %d" % (at - 1), 1.0)
    before = now(0), now(1)

    def take(slot, client):
        for drug in (BUFFOUT, MENTATS):
            admin("giveto %d %d" % (slot, drug), 0.5)
            client.send("useitem %d" % drug, 1.0)

    # The first player is past the good hours and in the bad ones, the second just starting.
    take(0, host)
    admin("timeskip 480", 2.0)
    take(1, second)
    during = now(0), now(1)
    check("the first player is down from the drugs, the second is up",
          during[0]["ag"] < before[0]["ag"] and during[1]["ag"] > before[1]["ag"],
          "before %s, now %s" % (before, during))

    # The second player is killed by a blow, as in a fight; the first by the operator.
    admin("cdamage 999", 3.0)
    check("the second player was killed by a blow", "is already dead" in admin("kill 1", 1.0))
    admin("revive 1", 2.0)
    admin("kill 0", 2.0)
    admin("revive 0", 2.0)
    for _week in range(4):
        admin("timeskip 10080", 2.0)
    after = now(0), now(1)
    fixed("the player who died in the bad hours is as before", after[0] == before[0],
          "before %s, four weeks later %s" % (before[0], after[0]))
    fixed("the player who died in the good hours is as before", after[1] == before[1],
          "before %s, four weeks later %s" % (before[1], after[1]))
    shutdown()


def prove_drugtravel():
    # Pull request 88. What a drug does wears off by timers. Leaving a map ended the timers
    # of every player but the host, as the game does for critters that stay behind, so a
    # second player who took Buffout before the party moved on had nothing left of it.
    BUFFOUT = 87

    def now(slot):  # a drug changes the value in effect, not the base one
        return dict((name, int(value)) for name, value in re.findall(r"(\w\w)  base -?\d+, current (-?\d+)", admin("stat %d" % slot, 0.3)))

    boot("arvillag.map")
    host, second = two_players()
    before = now(0), now(1)
    admin("giveto 1 %d" % BUFFOUT, 0.5)
    second.send("useitem %d" % BUFFOUT, 1.0)
    during = now(0), now(1)
    gain = {name: during[1][name] - before[1][name] for name in before[1] if during[1].get(name) != before[1][name]}
    check("the drug made the second player stronger, and only them",
          gain.get("st", 0) > 0 and during[0] == before[0], "second player %s" % gain)
    mark = len(logtext())
    admin("entermap 3", 4.0)
    check("the party moved to another map", "MAP" in logtext()[mark:] or "map" in logtext()[mark:])
    carried = now(1)
    fixed("the drug still works on the new map", carried == during[1], str(carried))
    for _week in range(4):
        admin("timeskip 11520", 1.5)
    after = now(0), now(1)
    check("a month later it has worn off", after == before,
          "since the start: host %s, second player %s" % tuple(
              {name: after[i][name] - before[i][name] for name in before[i] if after[i].get(name) != before[i][name]}
              for i in (0, 1)))
    shutdown()


NEWR3, MODINN = 56, 19
CAR_PID = 0x020003F1
CHOP_SHOP, CHOP_SHOP_CAR_TILE = 58, 18699
GVAR_PLAYER_GOT_CAR = 18
GVAR_CAR_PLACED_TILE = 633
NEW_RENO_AREA = 7
LADDER_PID = 0x0200008B
EVENT_PROMPT_ASK, EVENT_PROMPT_CLOSE = 63, 64
EXIT_GRID_PIDS = range(0x05000010, 0x05000018)


def car_here(client):
    return [tile for _net, pid, tile, _elev, _fid in snapshot_rows(client) if pid == CAR_PID]


def maps_entered(mark=0):
    return [int(n) for n in re.findall(r"\[wmsrv\] entered map=(\d+)", logtext()[mark:])]


def travel(host, order):
    """Open the world map on foot, give one order there and wait for the map it leads to."""
    mark = len(logtext())
    admin("entermap 0", 0.5)
    wait_for_log("[wmsrv] driver enter", mark, 20)
    time.sleep(1.0)
    mark = len(logtext())
    host.send(order, 0.5)
    wait_for_log("[wmsrv] entered map=", mark, 30)
    time.sleep(4.0)
    return maps_entered(mark)


def wait_for_log(text, mark, seconds):
    until = time.time() + seconds
    while time.time() < until:
        if text in logtext()[mark:]:
            return True
        time.sleep(0.3)
    return False


def prove_renocar():
    # Issue 52: "Enter New Reno with a car and leave it at Virgin Street. Then go to
    # Commercial Row on foot. Expected: car stays at Virgin Street. Actual: car is parked
    # near New Reno arms in Commercial Row."
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("gvar %d 1" % GVAR_PLAYER_GOT_CAR, 0.3)
    admin("fixcar park %d" % NEW_RENO_AREA, 0.5)
    admin("entermap %d" % NEWR3, 7.0)  # seen once, so the town map offers it
    admin("gvar %d -1" % GVAR_CAR_PLACED_TILE, 0.3)
    # The first car left in Virgin Street is stolen, by the game's own story. Here that is
    # over and the car has been won back (3); the theft has its turn at the end.
    admin("gvar %d 3" % GVAR_NEW_RENO_STOLEN_CAR, 0.3)
    admin("entermap %d" % NEWR1, 7.0)
    parked = car_here(host)
    check("the car is parked in Virgin Street", parked == [CAR_SPOT_TILE], "car at %s" % parked)
    maps = travel(host, "wmenter 2")  # on foot, out to the world map and into Commercial Row
    there = car_here(host)
    fixed("on foot in Commercial Row the car is not there", maps[-1:] == [NEWR3] and not there,
          "maps entered %s, car at %s; %s" % (maps, there, admin("gvar %d" % GVAR_CAR_PLACED_TILE, 0.2)))
    maps = travel(host, "wmenter 0")
    back = car_here(host)
    fixed("back in Virgin Street it stands where it was parked", maps[-1:] == [NEWR1] and back == [CAR_SPOT_TILE],
          "maps entered %s, car at %s" % (maps, back))
    # A trip in the car, with a stop in the open country (or whatever stops it on the way):
    # it must still come home with the party.
    nets = [net for net, pid, _t, _e, _f in snapshot_rows(host) if pid == CAR_PID]
    mark = len(logtext())
    if nets:
        host.send("use %d" % nets[0], 0.5)
    wait_for_log("[wmsrv] driver enter", mark, 40)
    time.sleep(4.0)
    drove = "inCar=1" in logtext()[mark:]
    mark = len(logtext())
    host.send("wmmove 860 880", 7.0)
    until = time.time() + 20
    while time.time() < until and not maps_entered(mark):
        host.send("encaccept", 0.5)
        host.send("wmenter", 1.5)
    out = maps_entered(mark)
    time.sleep(3.0)
    # An encounter they cannot avoid stops them on another map: then they drive on.
    for _ in range(4):
        mark = len(logtext())
        admin("entermap 0", 5.0)
        host.send("wmmove 923 922", 4.0)
        until = time.time() + 25
        while time.time() < until and not maps_entered(mark):
            host.send("encdecline", 0.5)
            host.send("wmenter", 1.5)
        time.sleep(3.0)
        home = maps_entered(mark)
        if home[-1:] == [NEWR1]:
            break
    check("after a trip in the car it is parked in Virgin Street again",
          drove and out and out[-1] != NEWR1 and home[-1:] == [NEWR1] and car_here(host) == [CAR_SPOT_TILE],
          "drove off: %s; stopped on map %s, came home to %s; car at %s" % (drove, out, home, car_here(host)))
    shutdown()


def prove_renotheft():
    # The story the parked car belongs to: the first one left in Virgin Street is stolen
    # while the party is away, and stands in the chop shop until they get it back.
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("gvar %d 1" % GVAR_PLAYER_GOT_CAR, 0.3)
    admin("fixcar park %d" % NEW_RENO_AREA, 0.5)
    admin("entermap %d" % NEWR1, 7.0)
    parked = car_here(host)
    travel(host, "wmenter 0")
    gone = car_here(host)
    state = admin("gvar %d" % GVAR_NEW_RENO_STOLEN_CAR, 0.2)
    admin("entermap %d" % CHOP_SHOP, 7.0)
    shop = car_here(host)
    check("the car left in Virgin Street is stolen while the party is away, and stands in the chop shop",
          parked == [CAR_SPOT_TILE] and gone == [] and state.endswith("= 1") and shop == [CHOP_SHOP_CAR_TILE],
          "car at %s, then %s (%s), in the chop shop at %s" % (parked, gone, state, shop))
    shutdown()


def cave_with_charge(seconds):
    """Both players under Modoc's outhouse, a lit stick of dynamite beside the rocks."""
    boot("arvillag.map")
    host, second = two_players()
    admin("entermap %d" % MODSHIT, 8.0)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("give %d" % DYNAMITE, 0.5)
    host.send("invdrop 999999 1", 1.0)
    packs = re.findall(r"no dude item netId=999999 ignored \(dude has:(.*)\)", logtext())
    charge = re.findall(r"\[net=(\d+) pid=%d " % DYNAMITE, packs[-1]) if packs else []
    ladder = [net for net, pid, _t, _e, _f in snapshot_rows(second) if pid == LADDER_PID]
    admin("warp %d" % (SHITTER_ROCKS_TILE + 2 - at), 1.0)
    host.send("useitem_armexplosive %d %d" % (DYNAMITE, seconds), 1.0)
    if charge:
        host.send("invdrop %s 1" % charge[0], 1.0)
    return host, second, ladder, bool(charge) and "control invdrop pid=" in logtext()


def prove_caveladder():
    # Issue 45 again, the way a player does it: light the charge by the rocks and climb
    # the ladder before it goes off.
    host, second, ladder, lit = cave_with_charge(60)
    maps = len(second.events(EVENT_MAP_TRANSITION))
    if ladder:
        second.send("use %d" % ladder[0], 14.0)
    out = len(second.events(EVENT_MAP_TRANSITION)) - maps
    flag = admin("gvar %d" % GVAR_MODOC_CAVE_ROCKS, 0.2)
    check("the second player climbs out, and the charge clears the rocks as the party leaves",
          lit and out == 1 and not flag.endswith("= 0"),
          "charge lit %s; ladder %s; map changes %s; %s" % (lit, ladder, out, flag))
    admin("entermap %d" % MODSHIT, 8.0)
    fixed("back in the cave the rocks are gone", not rocks_standing_after_last_load(host), "")
    shutdown()


def prove_cavestuck():
    # The other half of issue 45: whoever is still down there when the methane goes. Each
    # blast does up to 10,000 damage, and in co-op the dead are revived. In the original
    # game they climb out. The Restoration Project's rocks also shut the ladder for good
    # (GVAR 491), which needs a game folder with that mod to see.
    host, second, ladder, lit = cave_with_charge(10)
    time.sleep(16.0)
    blasts = re.findall(r"\[explode\] center tile=(\d+)", logtext())
    trap = admin("gvar 491", 0.2)
    state = admin("status", 0.5)
    admin("revive 0", 2.0)
    admin("revive 1", 2.0)
    admin("elevate 1 0", 2.0)
    maps = len(second.events(EVENT_MAP_TRANSITION))
    if ladder:
        second.send("use %d" % ladder[0], 1.0)
    until = time.time() + 20
    while time.time() < until and len(second.events(EVENT_MAP_TRANSITION)) == maps:
        time.sleep(0.5)
    left = len(second.events(EVENT_MAP_TRANSITION)) > maps
    check("the methane went off with both players in the cave", lit and len(blasts) >= 2,
          "blasts at %s; %s; %s" % (blasts, trap, state[:300]))
    fixed("a revived player can climb out", left, "map changes %d, then %d; %s" % (maps, len(second.events(EVENT_MAP_TRANSITION)), trap))
    admin("entermap %d" % MODSHIT, 8.0)
    check("and the rocks are gone the next time", not rocks_standing_after_last_load(host), "")
    shutdown()


def exit_tiles(client):
    return [tile for _n, pid, tile, elev, _f in snapshot_rows(client) if pid in EXIT_GRID_PIDS and elev == 0]


def prove_askexit():
    # Issue 19: one player stepping on an exit takes everybody. With F2_SERVER_ASK_EXIT=1
    # the others are asked first.
    boot("arvillag.map", extra={"F2_SERVER_ASK_EXIT": "1"})
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    exits = sorted(exit_tiles(host), key=lambda t: hex_distance(t, at))
    goal = exits[0] if exits else at
    near = goal + 1600  # eight rows short of the exit
    admin("warp %d" % (near - at), 1.0)

    def maps():
        return len(second.events(EVENT_MAP_TRANSITION))

    def step_on(seconds=25):
        """The host runs to the exit. Returns (map changes so far, the question's number)."""
        before, asked = maps(), len(second.events(EVENT_PROMPT_ASK))
        host.send("mv %d 1" % goal, 0.5)
        until = time.time() + seconds
        while time.time() < until and len(second.events(EVENT_PROMPT_ASK)) == asked and maps() == before:
            time.sleep(0.3)
        fresh = second.events(EVENT_PROMPT_ASK)[asked:]
        return before, (struct.unpack_from("<ii", fresh[-1], 0)[1] if fresh else None)

    before, prompt = step_on()
    time.sleep(2.0)
    check("the host steps on the exit: the second player is asked and nobody has left",
          prompt is not None and maps() == before, "exit at %s, question %s" % (goal, prompt))
    second.send("answer %d 0" % (prompt or 0), 3.0)
    check("the second player says no: the party stays", maps() == before and "answered NO" in logtext(), "")
    time.sleep(2.0)
    host.send("mv %d 1" % near, 5.0)
    before, prompt = step_on()
    host.send("mv %d 1" % near, 5.0)
    check("walking away from the exit takes the question back",
          prompt is not None and "exit question dropped: the player walked away" in logtext()
          and len(second.events(EVENT_PROMPT_CLOSE)) >= 1 and maps() == before, "")
    before, prompt = step_on()
    second.send("answer %d 1" % (prompt or 0), 6.0)
    check("the second player says yes: the party leaves", prompt is not None and maps() == before + 1,
          "question %s, map changes %d" % (prompt, maps() - before))
    admin("entermapat %d %d" % (ARVILLAG, near), 8.0)
    before, prompt = step_on()
    time.sleep(12.0)
    early = maps() > before
    time.sleep(12.0)
    check("nobody answers: the party leaves after twenty seconds",
          prompt is not None and not early and maps() == before + 1,
          "question %s, left early: %s, map changes %d" % (prompt, early, maps() - before))
    shutdown()


def prove_exitplain():
    # The same exit with the setting off, which is the default.
    boot("arvillag.map")
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    goal = min(exit_tiles(host), key=lambda t: hex_distance(t, at))
    admin("warp %d" % (goal + 1600 - at), 1.0)
    before = len(second.events(EVENT_MAP_TRANSITION))
    host.send("mv %d 1" % goal, 14.0)
    check("with the setting off the party leaves at once and nobody is asked",
          len(second.events(EVENT_MAP_TRANSITION)) == before + 1 and not second.events(EVENT_PROMPT_ASK), "")
    shutdown()


EVENT_LOOT_GRANT = 59
EVENT_WORLD_DELTA = 7
EVENT_INPUT_LOCK = 61
EVENT_FLOOR_LIGHT = 73
FULL_DAY = 65536


def event_stream(client):
    """Every event so far, in order: (type, body)."""
    data = bytes(client.buf)
    pos = 10
    while data[:4] == b"F2NS" and pos + 18 <= len(data):
        length = struct.unpack_from("<I", data, pos + 8)[0]
        if pos + 18 + length > len(data):
            return
        payload = data[pos + 18:pos + 18 + length]
        pos += 18 + length
        ep = 0
        while ep + 4 <= len(payload):
            etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
            yield etype, payload[ep + 4:ep + 4 + elen]
            ep += 4 + elen


def floor_levels(client):
    """The light level a viewer has for each floor: a map load puts full day, a world delta
    one level for the whole map, a floor light event one for each floor."""
    levels = [FULL_DAY] * 3
    for etype, body in event_stream(client):
        if etype == EVENT_MAP_TRANSITION:
            levels = [FULL_DAY] * 3
        elif etype == EVENT_WORLD_DELTA:
            mask = struct.unpack_from("<H", body, 0)[0]
            at = 2 + (4 if mask & 1 else 0)
            if mask & 2:
                levels = [struct.unpack_from("<i", body, at)[0]] * 3
        elif etype == EVENT_FLOOR_LIGHT:
            levels = list(struct.unpack_from("<iii", body, 0))
    return levels


def prove_floorlight():
    # Issue 37: "if party stays in New Reno's Commercial Row and one player goes downstairs
    # to basement of New Reno Arms it goes semi-dark for all party."
    #
    # The map's script gives the basement (floor 1) a level of its own and the street the
    # level of the hour, and asks which floor "the player" is on. One level was kept for the
    # whole map, so whoever the script ran for last decided for everyone.
    boot("newr2.map")
    host, second = two_players()
    admin("timeskip 240", 2.0)  # the middle of the day
    street = floor_levels(host)[0]
    admin("elevate 1 1", 3.0)
    below = floor_levels(host)
    check("it is day in the street before anybody goes down", street > 60000, "street %d" % street)
    fixed("the street stays in daylight when the second player goes down to the basement",
          below[0] == street, "street %d, basement %d" % (below[0], below[1]))
    # The map's script runs by itself every half minute, for the host in the street.
    time.sleep(33.0)
    later = floor_levels(second)
    fixed("the basement keeps its own light when the script runs again for the host",
          later[1] < later[0] and later[0] == street, "street %d, basement %d" % (later[0], later[1]))
    if not expect_defect:
        # Night falls while they are apart: the street goes dark, the basement does not care.
        admin("timeskip 720", 2.0)
        time.sleep(32.0)
        night = floor_levels(second)
        check("at night the street is darker than by day and the basement is as it was",
              night[0] < street and night[1] == later[1], "street %d, basement %d" % (night[0], night[1]))
    shutdown()


def put_host(tile):
    """Put the host on a hex (`warp` shifts them by that many)."""
    text = logtext()
    rows = re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=(\d+) pid=\S+ tile=(-?\d+)", text)
    net, at = rows[-1]
    steps = re.findall(r"\[evt\] MOVE    net=%s -?\d+->(-?\d+)" % net, text)
    admin("warp %d" % (tile - int(steps[-1] if steps else at)), 0.3)


FOOTLOCKER_PIDS = (0x80, 0x81, 0x84, 0x85, 0x86, 0x87)


def frames_of(client, net):
    """The art frames an object was given over the wire, in order."""
    frames = []
    for body in client.events(EVENT_OBJECT_DELTA):
        got, mask = struct.unpack_from("<iH", body, 0)
        if got != net or not mask & 512:
            continue
        at = 6 + 4 * bin(mask & 255).count("1")
        if mask & 256:
            at += 2 + 24 * struct.unpack_from("<H", body, at)[0]
        frames.append(struct.unpack_from("<i", body, at)[0])
    return frames


def prove_chestclose():
    # Issue 95: "When a lockable chest is in open mode, interacting with it still brings up
    # the loot menu ... Instead of closing the container like it does in the original game,
    # it grants access to the loot and in the same time closes it."
    boot("denbus1.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    tiles = [(net, tile) for net, pid, tile, elev in snapshot_objects(host)
             if pid in FOOTLOCKER_PIDS and tile > 0 and elev == 0]
    grants = lambda net: sum(1 for body in host.events(EVENT_LOOT_GRANT) if struct.unpack_from("<ii", body, 0)[1] == net)

    def use(net):
        """(how many times its contents were shown, what the message window said) for one use."""
        said, shown = len(host.console()), grants(net)
        host.send("loot %d" % net, 2.0)
        return grants(net) - shown, " ".join(text for text, _who, _channel in host.console()[said:])

    for net, tile in tiles[:5]:
        put_host(tile + 200)
        first = use(net)
        if first[0] == 1:
            break
    second, third = use(net), use(net)
    check("a closed container opens and shows what is in it", first[0] == 1, str(first))
    fixed("used again it closes, and shows nothing", second[0] == 0, str(second))
    if not expect_defect:
        check("used a third time it opens and shows its things again", third[0] == 1, str(third))
        check("the message window says which of the two happened",
              "search" in first[1] and "close" in second[1] and "search" in third[1], str((first, second, third)))
    shutdown()


GECKO_SKINNING = 73
SMILEY_PID, SMILEY_SCRIPT = 0x01000059, 83  # any speaking body, with his script
GVAR_SMILEY = 197


def pack_pids(client, net):
    """The pids a body carries, from the newest inventory the wire gave for it."""
    pids = None
    for body in client.events(EVENT_OBJECT_DELTA):
        got, mask = struct.unpack_from("<iH", body, 0)
        if got == net and mask & 256:
            at = 6 + 4 * bin(mask & 255).count("1")
            count = struct.unpack_from("<H", body, at)[0]
            pids = [struct.unpack_from("<i", body, at + 2 + 24 * i + 4)[0] for i in range(count)]
    return pids


def talk_through(client, net, picks, first_wait=6.0):
    """Talk to a body and give the answers, each one once its own line has come."""
    before = len(dialog_nodes(client))
    client.send("talk %d" % net, first_wait)
    for pick in picks:
        until = time.time() + 6
        while len(dialog_nodes(client)) <= before and time.time() < until:
            time.sleep(0.2)
        before = len(dialog_nodes(client))
        client.send("dsay %d" % pick, 1.2)
    return dialog_nodes(client)


def prove_skinning():
    # Issue 96: the perk Smiley teaches in Klamath went to the first player who had spoken to
    # him, not to the one who had him teach it. A lesson only one of the party may have is
    # also one nobody can go back for: he teaches it once. It is the party's now.
    boot("arvillag.map")
    host, second = two_players()
    admin("gvar %d 3" % GVAR_SMILEY, 0.5)  # rescued, back in Klamath
    at = int(re.findall(r"\[actors\] srv slot=1 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, SMILEY_SCRIPT), 1.5)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % SMILEY_PID, logtext()[mark:])
    nodes = talk_through(second, int(spawned[-1]) if spawned else -1, [0])
    check("the second player had Smiley teach the lesson", len(nodes) >= 2, "%s" % [(n[2][:60], n[3]) for n in nodes])
    lines = [(who, text) for text, who, _channel in second.console() + host.console() if "skin" in text.lower()]
    told = set(who for who, _text in lines)
    fixed("the host, who did not ask, is told that they know how to skin geckos now",
          net_of_slot(0) in told, "told: %s" % sorted(set(lines)))
    shutdown()


TEMPLE_GUARDIAN_PID = 0x01000112
SPEAR = 7


def prove_templechest():
    # Issue 94: before the last fight in the Temple of Trials the guardian puts "your" things
    # in the chest outside. "Every player's inventory should be placed in the chest outside
    # the door, not just the one's who talks to him."
    boot("arcaves.map")
    host, second = two_players()
    admin("give %d" % SPEAR, 0.5)
    admin("giveto 1 %d" % SPEAR, 1.5)
    had = pack_pids(second, net_of_slot(1))
    guards = [(net, tile) for net, pid, tile, elev in snapshot_objects(host)
              if pid == TEMPLE_GUARDIAN_PID and elev == 2 and tile > 0]
    admin("elevate 0 2", 0.8)
    admin("elevate 1 2", 0.8)
    net, tile = guards[-1] if guards else (-1, 20100)
    put_host(tile + 2)
    # "I have no more questions" and then "take my things".
    talk_through(host, net, [1, 0, 0])
    time.sleep(2.0)
    check("both players had a spear, and the guardian took the host's",
          had is not None and SPEAR in had and pack_pids(host, net_of_slot(0)) == [],
          "host %s, second had %s; %d critters on that floor" % (pack_pids(host, net_of_slot(0)), had, len(guards)))
    fixed("he took the second player's things as well", pack_pids(second, net_of_slot(1)) == [],
          "second player: %s" % pack_pids(second, net_of_slot(1)))
    shutdown()


LADDIE_PID, LADDIE_WELL = 0x010000A5, 17319


def prove_laddie():
    # Issue 101: "After Balthas lets me have Laddie (the dog), he should run to the well ...
    # He walks forward 1 tile then stops. After saving and reloading, he will move another
    # tile then stop."
    #
    # His own script takes him there, hex by hex around what is in the way: ask to run, and
    # while NOT anim_busy the move was refused, so ask for a nearer hex. Companions are told
    # they are never busy (their follow scripts are tuned to that), so every run was taken
    # for a refusal and cut down to one step. He starts in the street here: Balthas's door
    # is shut, and a dog opens no doors.
    boot("modmain.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    row = [(net, tile) for net, pid, tile, elev in snapshot_objects(host) if pid == LADDIE_PID and tile > 0]
    net, tile = row[0] if row else (-1, 20100)
    start = 20130
    put_host(tile + 1)
    admin("critwarp %d" % (start - tile), 0.3)
    put_host(start + 3)
    mark = len(logtext())
    out = admin("partyadd %d" % (LADDIE_PID & 0xFFFFFF), 0.5)
    time.sleep(14.0)
    steps = [(int(a), int(b)) for a, b in re.findall(r"\[evt\] MOVE    net=%d (-?\d+)->(-?\d+)" % net, logtext()[mark:])]
    first, last = (steps[0][0], steps[-1][1]) if steps else (start, start)
    check("Laddie joined, out in the street", bool(row) and "rc=0" in out and hex_distance(first, LADDIE_WELL) > 8,
          "%s, at %d" % (out, first))
    # How near he got: in the Restoration Project he comes back for the player and goes again.
    nearest = min([hex_distance(tile, LADDIE_WELL) for _, tile in steps] or [99])
    fixed("he runs to the well by himself", nearest <= 6,
          "from %d hexes to %d hexes from it, in %d steps"
          % (hex_distance(first, LADDIE_WELL), nearest, len(steps)))
    # "I also can't initiate dialog with the dog." The talk started, for ever short of its
    # first line: his script was still in the middle of the walk it could not finish.
    put_host(last + 1)
    nodes = talk_through(host, net, [], 4.0)
    for _ in range(3):
        if nodes:
            break
        nodes = talk_through(host, net, [], 3.0)  # he had moved on: ask again
    fixed("and he can be talked to", len(nodes) == 1, str([node[2:] for node in nodes]))
    shutdown()


GVAR_DEN_GANGWAR = 454
DENBUS2 = 7


def prove_gangwar():
    # Issue 102: told to charge, Lara's people set off one after the other, seconds apart, and
    # whoever came first fought alone. "All of them should start running at once and arrive to
    # their destination at the same time, so all of them could participate in the fight."
    boot("denbus1.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("gvar 471 1", 0.2)  # on Lara's side
    admin("gvar %d 9" % GVAR_DEN_GANGWAR, 0.2)
    mark = len(logtext())
    mark = len(logtext())
    admin("entermap %d" % DENBUS2, 0.0)
    began, first, moves, fight = time.time(), {}, {}, None
    while time.time() - began < 25 and fight is None:
        rows = re.findall(r"\[evt\] MOVE    net=(\d+) -?\d+->-?\d+ durMs=(\d+)", logtext()[mark:])
        moves = {}
        for net, ms in rows:
            first.setdefault(int(net), round(time.time() - began, 1))
            moves.setdefault(int(net), []).append(int(ms))
        if host.events(EVENT_COMBAT_ENTER):
            fight = round(time.time() - began, 1)
        time.sleep(0.05)
    # Those at a run: Lara's people (a body with no running art walks, as in the original).
    runners = sorted((first[net], net) for net, ms in moves.items() if ms[0] <= 200)[:3]
    check("Lara's people charge and there is a fight", len(runners) == 3 and fight is not None,
          "set off at %s s, fight at %s s" % ([when for when, _net in runners], fight))
    fixed("they set off together", len(runners) == 3 and runners[2][0] - runners[0][0] <= 0.4,
          "the third %.1f s after the first" % (runners[-1][0] - runners[0][0] if runners else -1))
    shutdown()


def prove_scenelock():
    # Issue 48: "Expected result: Full encounter plays, is not interactive but visible." After
    # pull request 70 the scene was seen by everybody, and any of them could walk into it and
    # attack: its script takes the controls away for one player, from inside the map load,
    # when nothing is sent, and the lock for the whole party found the lock taken already and
    # said nothing either.
    boot("arvillag.map")
    host, second = two_players()
    admin("timeskip 43200", 1.5)
    admin("timeskip 10080", 1.5)
    mark = len(logtext())
    admin("entermap 0", 4.0)
    host.send("wmmove 320 122", 0.5)
    until = time.time() + 40
    while time.time() < until and "[wmsrv] entered map=%d" % GAMMOVIE not in logtext()[mark:]:
        time.sleep(0.2)
    time.sleep(5.0)  # the scene walks the player it runs for to a place of their own first
    entered = logtext().rfind("[wmsrv] entered map=%d" % GAMMOVIE)
    locks = [struct.unpack_from("<ii", body, 0) for body in second.events(EVENT_INPUT_LOCK)]
    net = net_of_slot(1)
    at = int(re.findall(r"\[actors\] srv slot=1 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    steps = lambda: len(re.findall(r"\[evt\] MOVE    net=%s " % net, logtext()[entered:]))
    before = steps()
    for delta in (3, -3, 603, -603):
        second.send("mv %d 1" % (at + delta), 1.0)
    walked = steps() - before
    check("the scene's map is up, and the scene still playing", entered > 0
          and re.search(r"DESTROY net=\d+ pid=%d" % HORRIGAN_PID, logtext()[entered:]) is None, "")
    fixed("everybody is told that the controls are locked", (1, 0) in locks, str(locks))
    fixed("a player cannot walk into the scene", walked == 0, "%d steps" % walked)
    shutdown()


EVENT_DIALOG_PICK = 72


def prove_reviewpick():
    # Issue 97: the Review window of a conversation showed the answers of the one who talks
    # only on that player's own screen. Everybody else's list had the other side's lines alone.
    boot("arvillag.map")
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=1 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("gvar %d 3" % GVAR_SMILEY, 0.3)
    mark = len(logtext())
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, SMILEY_SCRIPT), 1.0)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % SMILEY_PID, logtext()[mark:])
    nodes = talk_through(second, int(spawned[-1]) if spawned else -1, [1])
    picks = [struct.unpack_from("<ii", body, 0) for body in host.events(EVENT_DIALOG_PICK)]
    check("the second player gave the second answer", len(nodes) == 2, "%d lines" % len(nodes))
    fixed("the host, who watches, is told which answer it was", picks == [(net_of_slot(1), 1)], str(picks))
    shutdown()


def game_clock(client):
    """The game time a viewer has, as (hour * 100 + minute), or None."""
    ticks = None
    for body in client.events(EVENT_WORLD_DELTA):
        if struct.unpack_from("<H", body, 0)[0] & 1:
            ticks = struct.unpack_from("<I", body, 2)[0]
    return None if ticks is None else ticks // 36000 % 24 * 100 + ticks // 600 % 60


GRISHAM_SCRIPT = 101


def prove_brahminnight():
    # Issue 99: Grisham sends the party to guard the herd at night. "If Player2 initiates the
    # quest via dialogue, it fails to advance or force the global game time to nighttime for
    # this player. As a result, the encounter often incorrectly takes place in broad daylight."
    boot("modmain.map")
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=1 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, GRISHAM_SCRIPT), 1.0)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % SMILEY_PID, logtext()[mark:])
    grisham = int(spawned[-1]) if spawned else -1
    before = [game_clock(c) for c in (host, second)]
    seen, asked = {}, 0
    until = time.time() + 45
    maps = len(second.events(EVENT_MAP_TRANSITION))
    while time.time() < until and len(second.events(EVENT_MAP_TRANSITION)) == maps:
        nodes = dialog_nodes(second)
        if len(nodes) <= asked:
            if "opts" not in seen:
                second.send("talk %d" % grisham, 0.2)
                seen["opts"] = 0
                time.sleep(2.0)
            time.sleep(0.1)
            continue
        asked = len(nodes)
        _speaker, _driver, reply, options = nodes[-1]
        texts = [o.lstrip("\x95 ") for o in options]
        pick = next((i for i, o in enumerate(texts) if o.startswith("Yes") or o.startswith("[DONE]") or o.startswith("[Done]")), None)
        if pick is None:
            pick = seen.get(reply, 0) % len(options)
            seen[reply] = pick + 1
        second.send("dsay %d" % pick, 0.4)
    time.sleep(6.0)
    after = [game_clock(c) for c in (host, second)]
    light = [floor_levels(c)[0] for c in (host, second)]
    check("the second player took the job, by day, and the party was taken to the pasture",
          len(second.events(EVENT_MAP_TRANSITION)) > maps and all(c is not None and 600 < c < 1800 for c in before),
          "clock before: %s" % before)
    check("it is night there for both of them, on the clock and on the ground",
          all(c is not None and (c >= 2000 or c < 500) for c in after) and all(l is not None and l < 0x8000 for l in light),
          "clock %s, light %s of 65536" % (after, light))
    shutdown()


def fight_turns(clients, seconds, until=None):
    """Everybody ends each turn they get. Who had a turn, in order, as net ids."""
    ended, stop = 0, time.time() + seconds
    while time.time() < stop and not (until and until()):
        order = turn_starts(clients[0])
        if len(order) > ended:
            ended = len(order)
            if os.environ.get("TURNS"):
                print("   %.1f %s" % (seconds - stop + time.time(), order[-1]))
            for client in clients:
                if order[-1] == client.net:
                    client.send("cendturn", 0.1)
        time.sleep(0.05)
    return turn_starts(clients[0])


def walk_up_to(slot, critters, seconds, done):
    """Put player `slot` beside one of `critters` {net: tile}, wherever it has wandered."""
    until, side = time.time() + seconds, 0
    while time.time() < until and not done():
        net = sorted(critters)[side // 4 % len(critters)]
        moved = re.findall(r"MOVE    net=%d \d+->(\d+)" % net, logtext())
        tile = int(moved[-1]) if moved else critters[net]
        admin("place %d %d" % (slot, tile + (1, -1, 200, -200)[side % 4]), 0.0)
        side += 1
        stop = time.time() + 1.2
        while time.time() < stop and not done():
            time.sleep(0.05)


def prove_twofloors():
    # Issue 98: "Player 2 goes down the ladder into the Toxic Caves while Player 1 and Player 3
    # stay above ... The geckos on the upper level completely ignore the players who stayed
    # behind ... If Player 2 engages in combat on the lower level, the other two players on the
    # upper level are permanently locked out of the turn order."
    boot("arvillag.map")
    host, second = two_players()
    admin("stat 0 en 10", 0.2)
    admin("stat 1 en 10", 0.2)
    admin("partyxp 0 200000", 1.0)  # they have to live through it
    admin("entermapat 12 17322", 4.0)   # upstairs, out of every gecko's sight
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    geckos = {net: (tile, e) for net, pid, tile, e in snapshot_objects(host) if pid in (0x1000050, 0x1000053)}
    floors = {net: e for net, (tile, e) in geckos.items()}
    fought = lambda: bool(host.events(EVENT_COMBAT_ENTER))
    quiet = not host.events(EVENT_COMBAT_ENTER)
    admin("elevate 1 1", 0.2)       # the second player is the last to change floors ...
    admin("place 1 18532", 1.0)     # ... and stands where no gecko sees them
    quiet = quiet and not host.events(EVENT_COMBAT_ENTER)
    walk_up_to(0, {n: t for n, (t, e) in geckos.items() if e == 0}, 9, fought)
    fixed("a gecko upstairs attacks the player who stayed there",
          quiet and bool(host.events(EVENT_COMBAT_ENTER)),
          "peace before: %s, fight: %s" % (quiet, bool(host.events(EVENT_COMBAT_ENTER))))
    # And the second player walks up to those downstairs.
    below = {n: t for n, (t, e) in geckos.items() if e == 1 and 17000 < t < 19000}
    walk_up_to(1, below, 1 if fought() else 9, lambda: False if fought() else fought())
    order = fight_turns((host, second), 6)
    who = lambda floor: sorted({n for n in order if n not in (host.net, second.net) and floors.get(n) == floor})
    fixed("both players get turns in that fight", host.net in order and second.net in order,
          "host %d, second %d" % (order.count(host.net), order.count(second.net)))
    fixed("and so do the geckos of both floors", bool(who(0)) and bool(who(1)),
          "upstairs %s, downstairs %s" % (who(0), who(1)))
    if not expect_defect:
        exits, before = len(host.events(EVENT_COMBAT_EXIT)), len(turn_starts(host))
        admin("elevate 1 2", 0.0)   # and on down, in the middle of it
        order = fight_turns((host, second), 5)[before:]
        check("a player going down another floor does not end it for the others",
              len(host.events(EVENT_COMBAT_EXIT)) == exits and order.count(host.net) > 3 and order.count(second.net) > 3,
              "ended: %s, turns since: host %d, second %d" % (len(host.events(EVENT_COMBAT_EXIT)) > exits,
                                                              order.count(host.net), order.count(second.net)))
        late = {floors.get(n) for n in order[len(order) // 2:] if n not in (host.net, second.net)}
        check("the geckos left alone on the middle floor stand down, those upstairs do not",
              late == {0}, "floors of the geckos still fighting: %s" % sorted(late, key=str))
        admin("elevate 0 2", 0.0)   # the host goes down there too: nobody is left to fight
        until = time.time() + 8
        while time.time() < until and len(host.events(EVENT_COMBAT_EXIT)) == exits:
            fight_turns((host, second), 0.5)
        check("and when both players have left them the fight is over",
              len(host.events(EVENT_COMBAT_EXIT)) == exits + 1, "ended: %s" % (len(host.events(EVENT_COMBAT_EXIT)) > exits))
    print("   " + str(re.findall(r"SERVER: (?:the fight|no fight)[^\r\n]*", logtext())[:6]))
    shutdown()


SKILL_STEAL = 10


def raise_steal(client, slot):
    """All the Steal skill there is, so that the dice hardly matter."""
    admin("sp %d 200" % slot, 0.5)
    client.send("sheetopen", 0.3)
    for _ in range(150):
        client.send("skillup %d" % SKILL_STEAL, 0.01)
    client.send("sheetclose", 1.0)


def robbed_from_behind(slot, pid):
    """Somebody to rob, with the player of `slot` right behind their back."""
    at = player_rows()[slot][0] + 3
    mark = len(logtext())
    admin("spawn %d 1 %d" % (pid, at), 1.0)
    net = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % pid, logtext()[mark:])[-1]
    at = [tile for tile in re.findall(r"net=%s[^\r\n]*?(?:tile=|->)(\d+)" % net, logtext()[mark:])][-1]
    admin("place %d %d" % (slot, int(at) + (1 if int(at) % 2 else 201)), 1.0)
    return int(net)


def prove_stealalone():
    # Issue 17: "when one player is stealing from an NPC, the steal screen opens for everyone and
    # the game stops until it is closed", and 27, what that screen showed of the thief. It is the
    # thief's alone now, and the world goes on around it.
    boot("arvillag.map")
    host, second = two_players()
    raise_steal(host, 0)
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    admin("give %d" % CAPS, 0.3)
    steps = lambda net, since: len(re.findall(r"\[evt\] MOVE    net=%s " % net, logtext()[since:]))
    told = lambda client: [text for text, addr, _ch in client.console() if addr in (0, client.net)]

    victim = robbed_from_behind(0, WEAK_PEASANT)
    host.send("skill %d %d" % (victim, SKILL_STEAL), 3.0)
    check("the thief is in the other's pockets", "steal session OPEN thief=net%d" % host.net in logtext(), "")
    mark = len(logtext())
    where = player_rows()[1][0]
    for delta in (2, -2, 400, -400):
        second.send("mv %d 1" % (where + delta), 1.2)
    others = {n for n in re.findall(r"\[evt\] MOVE    net=(\d+) ", logtext()[mark:])} - {str(host.net), str(second.net)}
    fixed("the other player walks about meanwhile", steps(second.net, mark) >= 2, "%d steps" % steps(second.net, mark))
    fixed("and so do the villagers", len(others) >= 1, "%d of them" % len(others))
    check("the one being robbed stands still", str(victim) not in others, "")
    if not expect_defect:
        check("the other player was told who is stealing, once",
              sum("is stealing from" in text for text in told(second)) == 1, str(told(second)[-3:]))
        second.send("skill %d %d" % (victim, SKILL_STEAL), 4.0)
        check("a second thief has to wait", "Tester is stealing from someone already. One thief at a time." in told(second),
              str(told(second)[-2:]))
    second.send("stake %d 1" % CAPS, 0.5)
    second.send("sdone", 1.0)
    check("and cannot close or use the first one's screen", "steal session CLOSE" not in logtext(), "")
    if expect_defect:
        shutdown()
        return

    # The dice still have their say. A slow peasant robbed from behind hardly ever notices, but
    # now and then does: then there is another one.
    moves = []
    for _ in range(4):
        mark = len(logtext())
        host.send("splant %d 1" % CAPS, 1.0)
        host.send("stake %d 1" % CAPS, 1.0)
        host.send("sdone", 1.5)
        moves = re.findall(r"steal (plant|take) pid=%d qty=1 rc=(\d)" % CAPS, logtext()[mark:])
        if moves == [("plant", "0"), ("take", "0")]:
            break
        host.send("skill %d %d" % (robbed_from_behind(0, WEAK_PEASANT), SKILL_STEAL), 2.5)
    check("the thief slips a thing in, takes it out again and leaves unnoticed",
          moves == [("plant", "0"), ("take", "0")] and "caught=0 xp=30" in logtext()[mark:], str(moves))
    check("and is paid for it when the screen closes",
          sum("for successfully using your Steal skill" in text for text in told(host)) == 1,
          str([text for text in told(host) if "Steal skill" in text]))
    check("which the other player is not told", not any("Steal skill" in text for text in told(second)), "")
    shutdown()


def prove_stealends():
    # The other half of 17: what closes the screen, now that nothing waits for it.
    boot("arvillag.map")
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    closed = lambda: re.findall(r"steal session CLOSE thief=net(\d+) caught=(\d) xp=\d+(?: why=([^\r\n]*))?", logtext())
    victim = robbed_from_behind(0, WEAK_PEASANT)
    host.send("skill %d %d" % (victim, SKILL_STEAL), 2.5)
    second.send("cstart", 2.0)
    fixed("a fight ends it", closed() == [(str(host.net), "0", "a fight started")]
          and bool(second.events(EVENT_COMBAT_ENTER)), str(closed()))
    if not expect_defect:
        for _ in range(3):
            for client in (host, second):
                client.send("cendcombat", 0.4)
        host.send("skill %d %d" % (victim, SKILL_STEAL), 2.5)
        admin("entermap 5", 4.0)
        check("so does leaving the map", closed()[1:] == [("0", "0", "the map changed")], str(closed()[1:]))
        victim = robbed_from_behind(1, WEAK_PEASANT)
        second.send("skill %d %d" % (victim, SKILL_STEAL), 2.5)
        admin("kill 1", 1.5)
        check("and the thief's death", closed()[2:] == [(str(second.net), "0", "you are dead")], str(closed()[2:]))
        victim = robbed_from_behind(0, WEAK_PEASANT)
        host.send("skill %d %d" % (victim, SKILL_STEAL), 2.5)
        host.close()
        time.sleep(2.0)
        check("and the thief leaving the game, the first player too",
              closed()[3:] == [(str(host.net), "0", "you left the game")], str(closed()[3:]))
    shutdown()


def prove_stealcaught():
    # And being caught, by a raider looking straight at the hand.
    boot("arvillag.map")
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    for _ in range(3):
        admin("giveto 1 %d" % DYNAMITE, 0.2)
    mark = len(logtext())
    admin("spawn %s 1 %d" % (RAIDER, player_rows()[1][0] + 2), 1.0)
    victim = int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454", logtext()[mark:])[-1])
    for _ in range(3):
        second.send("skill %d %d" % (victim, SKILL_STEAL), 3.0)
        for _ in range(6):
            if "caught=1" in logtext():
                break
            second.send("splant %d 1" % DYNAMITE, 0.7)
            second.send("stake %d 1" % DYNAMITE, 0.7)
    closing = re.findall(r"steal session CLOSE thief=net(\d+) caught=1", logtext())
    check("somebody clumsy is caught at it, and the screen closes", closing == [str(second.net)], str(closing))
    check("and is told so", any("caught" in text.lower() for text, addr, _ch in second.console() if addr == second.net),
          str([text for text, addr, _ch in second.console() if addr == second.net][-3:]))
    shutdown()


STUART_LITTLE = 0x010001B2
CORNER_TILE = 24479
GLOVES = 496
EAR = 484
SKILL_UNARMED = 3
GVAR_FIGHT_LEVEL = 504


def raise_skill(client, slot, skill, times=150):
    admin("sp %d 200" % slot, 0.4)
    client.send("sheetopen", 0.3)
    for _ in range(times):
        client.send("skillup %d" % skill, 0.01)
    client.send("sheetclose", 0.8)


def moved_to(net, since):
    """Every tile the body was put on or walked to since that point of the log."""
    return [int(tile) for tile in re.findall(r"\[evt\] MOVE    net=%d -?\d+->(\d+)" % net, logtext()[since:])]


def sign_up(level, stats=("st 10", "en 10", "ag 10", "ch 6"), xp=1000000, pace="25", bell=True):
    """Both stand by Stuart Little, and the SECOND player has him set up a match. Gives the
    two clients, the log position of the start and the boxer's net id."""
    # Thirty times as fast as people box: a match is mostly the announcer talking.
    boot("newr2.map", extra={"F2_SERVER_PACE_MS": pace})
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    stuart = [(net, tile) for net, pid, tile, elev in snapshot_objects(host) if pid == STUART_LITTLE][-1]
    admin_lines(["stat 1 " + what for what in stats]
                + ["partyxp 0 %d" % xp, "gvar %d %d" % (GVAR_FIGHT_LEVEL, level),
                   "timeskip 2880",  # the dice know no criticals on a game's first day
                   "sp 1 200"]
                + ["giveto %d %d" % (slot, pid) for slot in (0, 1) for pid in (SPEAR, DYNAMITE)]
                + ["place 0 %d" % (stuart[1] + 4), "place 1 %d" % (stuart[1] + 1)], 1.0)
    raise_skill(second, 1, SKILL_UNARMED, 60)
    mark = len(logtext())
    talk_through(second, stuart[0], [0, 1, 0, 0, 0], 2.0)
    until = time.time() + 25
    while bell and time.time() < until and not second.events(EVENT_COMBAT_ENTER):
        time.sleep(0.2)
    return host, second, mark, (turn_starts(second) or [-1])[0]


def prove_boxring():
    # Issue 50: "Only one fighter is allowed inside boxing ring to fight. Actual result: all
    # active players get inside boxing ring. It was Player3 who talked with Stuart Little, and
    # he and Player1 are allowed to fight at the same time."
    host, second, mark, boxer = sign_up(0)
    check("a match starts for the player who signed up", boxer > 0 and CORNER_TILE in moved_to(second.net, mark),
          "boxer net %d; the second player went to %s" % (boxer, moved_to(second.net, mark)))
    fixed("the other player stays outside the ring", moved_to(host.net, mark) == [], str(moved_to(host.net, mark)))
    bare = pack_pids(second, second.net)
    check("only the boxer's gear is put away, and the gloves are on",
          bare is not None and SPEAR not in bare and GLOVES in bare and SPEAR in (pack_pids(host, host.net) or [SPEAR]),
          "boxing with %s" % bare)
    rounds, ended, nodes = 0, 0, len(dialog_nodes(second))
    until = time.time() + 40
    while time.time() < until and len(dialog_nodes(second)) == nodes:
        order = turn_starts(second)
        if len(order) > ended:
            ended = len(order)
            if order[-1] == second.net:
                for _ in range(3):
                    second.send("cattack %d" % boxer, 0.03)
                second.send("cendturn", 0.05)
            elif order[-1] == host.net:
                host.send("cendturn", 0.05)
        time.sleep(0.02)
    order = turn_starts(second)
    fixed("and has no turn in the fight", second.net in order and host.net not in order,
          "turns: the boxer %d, the player in the ring %d, the one outside %d"
          % (order.count(boxer), order.count(second.net), order.count(host.net)))
    if not expect_defect:
        talk = dialog_nodes(second)
        check("when it is over Stuart talks to the one who boxed", len(talk) > nodes,
              str([(node[1], node[2][:70]) for node in talk[nodes:]]))
        check("who has the gear back, and the gloves off",
              SPEAR in pack_pids(second, second.net) and GLOVES not in pack_pids(second, second.net),
              str(pack_pids(second, second.net)))
        check("the other player never moved", moved_to(host.net, mark) == [], str(moved_to(host.net, mark)))
        host.send("dsay 0", 1.0)
        held = len(dialog_nodes(second))
        mark = len(logtext()) - 2000
        second.send("dsay 0", 1.5)
        check("only the boxer can answer him", held == len(talk) and "control dsay dropped" in logtext()[mark:], "")
        for _ in range(6):
            if "[dialog] SEND end" in logtext()[mark + 2000:]:
                break
            second.send("dsay 0", 0.6)
        at = moved_to(host.net, 0)[-1]
        mark = len(logtext())
        host.send("mv %d 1" % (at - 2), 1.0)
        check("and the other player is free to walk again", moved_to(host.net, mark) != [], str(moved_to(host.net, mark)))
    shutdown()


def prove_boxdeath():
    # Found on the way to 51: the player in the ring dies there. Alone that is the end of the
    # game. With others left, the boxer's script waits for somebody to lie down, and with the
    # others passed over there was no turn left to wait for.
    host, second, mark, boxer = sign_up(0)
    nodes = len(dialog_nodes(host))
    admin("kill 1", 0.5)
    ended, until = 0, time.time() + 30
    while time.time() < until and len(dialog_nodes(host)) == nodes:
        order = turn_starts(host)
        if len(order) > ended:
            ended = len(order)
            if order[-1] == host.net:
                host.send("cendturn", 0.02)
        time.sleep(0.1)
    check("the player in the ring is killed", "died: its pack is sent whole" in logtext()[mark:], "")
    check("the match is over then, and Stuart talks to somebody who can answer", len(dialog_nodes(host)) > nodes,
          str([node[2][:80] for node in dialog_nodes(host)[nodes:]]))
    # The second answer is "(Leave.)". The first asks for another chance, and after that it
    # is "(Smile calmly, nod, then attack him.)": a fight with half of New Reno.
    mark = len(logtext())
    host.send("dsay 1", 1.0)
    check("who leaves it at that", "[dialog] SEND end" in logtext()[mark:], "")
    at = moved_to(host.net, 0)[-1]
    mark = len(logtext())
    host.send("mv %d 1" % (at - 2), 1.0)
    check("and the game goes on", moved_to(host.net, mark) != [], str(moved_to(host.net, mark)))
    check("the dead one has the gear back", SPEAR in pack_pids(host, second.net), str(pack_pids(host, second.net)))
    admin("revive 1", 1.0)
    second.send("mv %d 1" % (moved_to(second.net, 0)[-1] + 2), 1.0)
    check("and can be brought back", "actor is dead" not in logtext()[mark:], "")
    shutdown()


def prove_boxear():
    # Issue 51: "Player hit by the Masticator loses that character's ear and 1 point of Charisma
    # with it. Actual result: ear is added to the inventory, but no Charisma loss." Whose ear it
    # was hung on who stood nearest. The original rolls his Unarmed skill, less the victim's hit
    # points, for it: so somebody small, with a doctor's bag of stimpaks.
    # A match is over after seven or eight of his turns, and in half of them he bites nobody.
    for match in range(1, 7):
        host, second, mark, boxer = sign_up(3, ("en 10", "st 1", "ag 10", "ch 6"), 0)
        charisma = lambda slot: int(re.search(r"ch +base (\d+)", admin("stat %d" % slot, 0.0)).group(1))
        admin_lines(["giveto 1 40"] * 40, 0.0)
        before = [charisma(0), charisma(1)]
        ended, until, nodes = 0, time.time() + 60, len(dialog_nodes(host)) + len(dialog_nodes(second))
        ears = lambda client: (pack_pids(client, client.net) or []).count(EAR)
        while (time.time() < until and not ears(second) and not ears(host)
               and len(dialog_nodes(host)) + len(dialog_nodes(second)) == nodes):
            order = turn_starts(second)
            if len(order) > ended:
                ended = len(order)
                if order[-1] == second.net:
                    for _ in range(3):
                        second.send("useitem 40", 0.03)
                for client in (host, second):
                    if order[-1] == client.net:
                        client.send("cendturn", 0.02)
            time.sleep(0.05)
        time.sleep(0.5)
        if ears(second) or ears(host) or match == 6:
            break
        shutdown()
    time.sleep(1.0)
    after = [charisma(0), charisma(1)]
    check("the Masticator bites an ear off", ears(second) + ears(host) == 1,
          "match %d, after %d of his turns" % (match, turn_starts(second).count(boxer)))
    fixed("the ear of the one in the ring, who loses a point of Charisma with it",
          ears(second) == 1 and after == [before[0], before[1] - 1],
          "ears: outside %d, in the ring %d; Charisma before %s, after %s" % (ears(host), ears(second), before, after))
    shutdown()


def party_fight(with_raider):
    """Two players side by side in the Temple of Trials. The host starts a fight and hits the other one."""
    boot("arcaves.map")  # no villagers to take offence
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    # A hit on a friend is only held against him when the target's Intelligence roll fails.
    # 2 is the least the default character can have (Gifted); a 1 is refused, and with the 5 they
    # start with both of them forgive often enough to end the fight.
    admin_lines(["stat 0 in 2", "stat 1 in 2", "partyxp 0 60000", "place 0 %d" % at, "place 1 %d" % (at - 1)], 1.0)
    if with_raider:
        # A hex nearer in the list than the fire pit, which counts as a critter too.
        admin("spawn %s 1 %d" % (RAIDER, at + 1), 1.0)
    host.send("cstart", 3.0)
    wait_for_turn_of(host, 0, {0: host, 1: second})
    if with_raider:  # the raider first: the friend is then who the host hit last
        raider = int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454", logtext())[-1])
        host.send("cattack %d" % raider, 3.0)
    host.send("cattack %d" % second.net, 3.0)
    return host, second


def rounds(host, second, count):
    """End both players' turns until the fight is over, or `count` turns have passed."""
    exits, seen, until = len(host.events(EVENT_COMBAT_EXIT)), 0, time.time() + 40
    while time.time() < until and count and len(host.events(EVENT_COMBAT_EXIT)) == exits:
        order = turn_starts(host)
        if len(order) > seen and order[-1] in (host.net, second.net):
            seen = len(order)
            count -= 1
            (host if order[-1] == host.net else second).send("cendturn", 0.1)
        time.sleep(0.1)
    return len(host.events(EVENT_COMBAT_EXIT)) > exits


def prove_teamhit():
    host, second = party_fight(True)
    check("the host has hit the other player in a fight with a raider",
          any("You attack Brother" in line[0] for line in host.console()), str([line[0] for line in host.console()][-4:]))
    # cdamage hits whoever is nearest to the host: the raider, once the friend has stepped back.
    admin("place 1 %d" % (int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1]) + 1000), 1.0)
    mark = len(host.console())
    admin("cdamage 999", 3.0)
    said = [line[0] for line in host.console()[mark:]]
    check("the raider dies, and only the raider",
          any("Raider" in line and "killed" in line for line in said)
          and not any(re.search("Brother was|You were", line) for line in said), str(said))
    over = rounds(host, second, 8)
    if not over:
        host.send("cendcombat", 3.0)
        over = len(host.events(EVENT_COMBAT_EXIT)) > 0
    fixed("the raider is dead and the fight is over", over, str([line[0] for line in host.console()][-3:]))
    shutdown()
    # A fight of two players only is theirs, and goes on as it did.
    host, second = party_fight(False)
    check("two players who fight each other keep their fight", not rounds(host, second, 4), "")
    shutdown()


def prove_charge():
    # Player 2's own charge: the perk is theirs, and so is what it kills.
    boot("arvillag.map")
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    spot = at + 2400
    admin_lines(["partyxp 0 400000", "sp 1 500"] + ["skillup 1 11"] * 120 + ["perkpick 1 82",
                 "place 1 %d" % spot], 2.0)
    admin("spawn %s 1 %d" % (RAIDER, spot + 2), 1.0)
    admin("giveto 1 %d" % DYNAMITE, 0.5)
    second.send("invdrop 999999 1", 1.0)  # refused: the refusal lists the pack with netIds
    charge = re.findall(r"\[net=(\d+) pid=%d " % DYNAMITE, logtext())
    second.send("useitem_armexplosive %d 20" % DYNAMITE, 1.0)
    if charge:
        second.send("invdrop %s 1" % charge[-1], 1.0)
    admin("place 1 %d" % (spot - 6), 1.0)  # out of the blast, in the raider's reach
    until = time.time() + 60
    while time.time() < until and "[explode] pid=" not in logtext():
        time.sleep(0.5)
    time.sleep(3)
    blast = re.findall(r"\[explode\] pid=\d+ .*dmg=(\d+)-(\d+)", logtext())
    fixed("the second player's Demolition Expert counts", blast[:1] == [("40", "60")], str(blast))
    rounds(host, second, 4)
    # Villagers and the raider stand by it. Whoever it hurt and left alive goes for its owner.
    after = [line[0] for line in second.console()]
    fixed("and those it hurt go for them, not for the host",
          any(line.endswith("attacks you.") and not line.startswith("Tester") for line in after)
          and not any("attacks Tester" in line for line in after), str(after[-10:]))
    shutdown()
    # A blast that catches only the party: nobody is made to fight a teammate.
    boot("arvillag.map")
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    admin_lines(["partyxp 0 400000", "place 1 %d" % spot, "place 0 %d" % (spot + 2), "giveto 1 %d" % DYNAMITE], 1.0)
    admin("spawn 0x01000059 1 %d 9" % (spot - 2), 1.5)
    admin("partyadd 89 1", 1.0)
    second.send("useitem_armexplosive %d 10" % DYNAMITE, 1.0)
    until = time.time() + 40
    while time.time() < until and "[explode] pid=" not in logtext():
        time.sleep(0.5)
    time.sleep(5)
    seen = [len(host.events(EVENT_COMBAT_ENTER)), len(host.events(EVENT_COMBAT_EXIT))]
    if seen[0] > seen[1]:
        rounds(host, second, 6)
        seen = [len(host.events(EVENT_COMBAT_ENTER)), len(host.events(EVENT_COMBAT_EXIT))]
    check("after player 2's blast on the party no fight is left running", seen[0] == seen[1],
          "fights %d, ended %d; %s" % (seen[0], seen[1], [line[0] for line in host.console()][-6:]))
    shutdown()


def box_leave(between):
    """The boxer's game is closed, in the first round or right after it."""
    host, second, mark, boxer = sign_up(0)
    net = second.net
    check("a match starts", boxer > 0, "boxer net %d" % boxer)
    if between:
        seen, until = 0, time.time() + 40
        while time.time() < until and not second.events(EVENT_COMBAT_EXIT):
            order = turn_starts(second)
            if len(order) > seen and order[-1] in (second.net, host.net):
                seen = len(order)
                (second if order[-1] == net else host).send("cendturn", 0.02)
            time.sleep(0.02)
    second.close()
    clients.remove(second)
    nodes = len(dialog_nodes(host))
    until = time.time() + 30
    while time.time() < until and len(dialog_nodes(host)) == nodes:
        time.sleep(0.3)
    fixed("the boxer is gone, the match is closed and Stuart talks to the one who is left",
          len(dialog_nodes(host)) > nodes, str([node[2][:60] for node in dialog_nodes(host)[nodes:]]))
    host.send("dsay 1", 1.5)
    at = moved_to(host.net, 0)[-1]
    place = len(logtext())
    host.send("mv %d 1" % (at - 2), 1.5)
    fixed("who is free to walk", moved_to(host.net, place) != [], str(moved_to(host.net, place)))
    second = Client("Brother")
    time.sleep(2.0)
    second.send("login Brother", 5.0)
    second.send("invdrop 999999 1", 1.0)  # refused: the refusal lists the pack
    listed = re.findall(r"netId=999999 ignored \(dude has:(.*)\)", logtext())
    pack = [int(pid) for pid in re.findall(r"pid=(\d+)", listed[-1])] if listed else []
    fixed("the boxer comes back with all the gear and no gloves", SPEAR in pack and GLOVES not in pack, str(pack))
    if not expect_defect:
        stuart = [(n, tile) for n, pid, tile, elev in snapshot_objects(second) if pid == STUART_LITTLE][-1]
        # "Another chance" is a Speech roll in Stuart's script (Node976), the wrong way round: who
        # makes the roll is asked whether the Masticator bit their ears off, who fails it gets the
        # match. Both are the game's own answers.
        admin_lines(["timeskip 2880", "place 1 %d" % (stuart[1] + 1)], 1.0)
        place = len(logtext())
        talk_through(second, stuart[0], [0, 0], 2.0)  # "another chance", "right now"
        said = [(node[2][:60], node[3]) for node in dialog_nodes(second)]
        refused = "bite your ears off" in str(said)
        until = time.time() + 20
        while time.time() < until and not refused and "a boxing match for slot=1" not in logtext()[place:]:
            time.sleep(0.3)
        check("and can sign up again" + (" (asked, and turned down by the roll)" if refused else ""),
              refused or "a boxing match for slot=1" in logtext()[place:], str(said))
    shutdown()


def prove_boxdrop():
    box_leave(False)


def prove_boxaway():
    box_leave(True)


ROBO_LAUNCHER = 270


def pack_rows(client):
    """(netId, pid, quantity, flags) of every top-level stack the host carries."""
    pack_net(client, 1)
    packs = re.findall(r"no dude item netId=999999 ignored \(dude has:(.*)\)", logtext())
    return [(int(n), int(p), int(q), int(f, 16)) for n, p, q, f in
            re.findall(r"\[net=(\d+) pid=(\d+) qty=(\d+) f=0x([0-9A-Fa-f]+)\]", packs[-1])]


def worn_or_held(client, pid):
    return [bool(f & 0x07000000) for _n, p, _q, f in pack_rows(client) if p == pid]


def footlocker(host):
    net, tile = [(n, t) for n, pid, t, e in snapshot_objects(host) if pid in FOOTLOCKER_PIDS and t > 0 and e == 0][0]
    admin("place 0 %d" % (tile + 1), 1.0)
    host.send("loot %d" % net, 3.0)
    return net, tile


def armor_line(slot):
    """(pid worn, armor class) as of the newest armor verb of this player."""
    rows = re.findall(r"\[armor\] \w+ slot=%d worn pid=(-?\d+) ac=(-?\d+)" % slot, logtext())
    return (int(rows[-1][0]), int(rows[-1][1])) if rows else (None, None)


def prove_wornput():
    # Putting the spare of the armor or gun you have on into a box put away the one you
    # were wearing or holding, and left you with its protection.
    boot("denbus1.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    net = footlocker(host)[0]
    host.send("invunwield 2", 1.0)
    bare = armor_line(0)[1]
    admin("give %d" % LEATHER_ARMOR, 0.5)
    host.send("invwield %s 0" % pack_net(host, LEATHER_ARMOR), 2.0)
    admin("give %d" % LEATHER_ARMOR, 0.5)
    host.send("put %d %d" % (net, LEATHER_ARMOR), 2.0)
    kept = worn_or_held(host, LEATHER_ARMOR)
    fixed("the spare goes into the box and the worn armor stays on", kept == [True], "leather stacks worn: %s" % kept)
    host.send("invunwield 2", 1.0)
    fixed("taking it off brings the armor class back", armor_line(0)[1] == bare,
          "bare %s, now %s" % (bare, armor_line(0)[1]))
    admin("give %d" % SPEAR, 0.5)
    host.send("invwield %s 1" % pack_net(host, SPEAR), 2.0)
    admin("give %d" % SPEAR, 0.5)
    host.send("put %d %d" % (net, SPEAR), 2.0)
    kept = worn_or_held(host, SPEAR)
    fixed("the spare spear goes into the box and the held one stays in hand", kept == [True],
          "spear stacks held: %s" % kept)
    shutdown()


def prove_lootgear():
    # Take All gave you the hidden built-in weapons of what you looted, and armor taken off
    # a dead player left its protection on them.
    boot("denbus1.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    net, box = footlocker(host)
    admin("give %d" % ROBO_LAUNCHER, 0.5)
    admin("give %d" % SPEAR, 0.5)
    host.send("put %d %d" % (net, ROBO_LAUNCHER), 2.0)
    host.send("put %d %d" % (net, SPEAR), 2.0)
    host.send("takeall %d" % net, 2.0)
    pids = [p for _n, p, _q, _f in pack_rows(host)]
    fixed("Take All brings the spear and leaves the hidden launcher", SPEAR in pids and ROBO_LAUNCHER not in pids,
          "host carries pids %s" % pids)

    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    her = net_of_slot(1)
    admin("give %d" % LEATHER_ARMOR, 0.5)
    spare = pack_net(host, LEATHER_ARMOR)
    host.send("invdrop %s 1" % spare, 1.5)
    admin("place 1 %d" % (box + 2), 1.0)
    second.send("get %s" % spare, 6.0)
    second.send("invunwield 2", 1.0)
    bare = armor_line(1)[1]
    second.send("invwield %s 0" % pack_net(second, LEATHER_ARMOR), 2.0)
    dressed = armor_line(1)[1]
    admin("kill 1", 3.0)
    # Where she stands since she walked to the armor.
    hers = int(re.findall(r"interact FIRE get .*? actorTile=(\d+)", logtext())[-1])
    admin("place 0 %d" % (hers + 1), 1.0)
    host.send("take %d %d" % (her, LEATHER_ARMOR), 2.0)
    taken = LEATHER_ARMOR in [p for _n, p, _q, _f in pack_rows(host)]
    admin("revive 1", 3.0)
    second.send("invunwield 2", 1.0)
    fixed("armor taken off a dead player takes its protection with it",
          taken and dressed > bare and armor_line(1) == (-1, bare),
          "taken=%s; her armor class bare %s, dressed %s, after revive %s" % (taken, bare, dressed, armor_line(1)[1]))
    shutdown()


def prove_tradekeep():
    # In a player trade: the spare of what you wear can be offered, a save cannot be made
    # over the tables, and goods on the tables survive a map change.
    boot("arvillag.map")
    host, second = two_players()
    b = net_of_slot(1)
    admin("give %d" % LEATHER_ARMOR, 0.5)
    host.send("invwield %s 0" % pack_net(host, LEATHER_ARMOR), 2.0)
    admin("give %d" % LEATHER_ARMOR, 0.5)
    for _ in range(3):
        admin("give %d" % SPEAR, 0.3)
    spears = sum(q for _n, p, q, _f in pack_rows(host) if p == SPEAR)
    host.send("talk %d" % b, 5.0)
    prompt = re.findall(r"trade INVITE prompt (\d+)", logtext())
    second.send("answer %s 1" % (prompt[-1] if prompt else 0), 2.0)
    host.send("boffer %d 1" % LEATHER_ARMOR, 2.0)
    fixed("the spare armor can be offered while the other one is worn",
          "offers pid=%d " % LEATHER_ARMOR in logtext() and worn_or_held(host, LEATHER_ARMOR) == [True],
          "leather stacks in the pack, worn: %s" % worn_or_held(host, LEATHER_ARMOR))
    host.send("boffer %d 0" % SPEAR, 2.0)
    said = admin("save 3", 2.0)
    fixed("the operator cannot save while goods lie on the table", "not now" in said, said[-160:])
    admin("entermap 5", 6.0)
    after = sum(q for _n, p, q, _f in pack_rows(host) if p == SPEAR)
    fixed("the offered spears are back in the pack after the map changes", spears == 3 and after == spears,
          "spears before %d, after %d" % (spears, after))
    shutdown()


def prove_lockedbox():
    # A client that sends the loot verbs by itself could empty a locker nobody had unlocked.
    boot("vctyctyd.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    shut = None
    for net, pid, tile, elev in snapshot_objects(host):
        if pid in FOOTLOCKER_PIDS and tile > 0 and elev == 0 and shut is None:
            admin("place 0 %d" % (tile + 1), 1.0)
            host.send("loot %d" % net, 2.0)
            if "loot netId=%d did not open" % net in logtext():
                shut = net
    admin("give %d" % SPEAR, 0.5)
    host.send("put %d %d" % (shut or 0, SPEAR), 2.0)
    pids = [p for _n, p, _q, _f in pack_rows(host)]
    fixed("nothing can be put into (or taken out of) a locked container", shut is not None and SPEAR in pids,
          "locked container %s; host carries pids %s" % (shut, pids))
    shutdown()
EVENT_FADE_OUT, EVENT_FADE_IN = 20, 21


# A talking villager-shaped body with a slaver greeter's script: he starts the talk himself.
GREETER_SCRIPT = 915


def prove_talkdriver():
    # Who answers a conversation: the one whose action opened it, otherwise the living,
    # connected player nearest to the speaker. Never a player who only clicked some scenery
    # before, never a dead one.
    boot("arvillag.map")
    host, second = two_players()
    host_net, second_net = net_of_slot(0), net_of_slot(1)
    at = {int(a): int(b) for a, b in re.findall(r"\[actors\] srv slot=(\d) obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())}

    def spawn(tile, script):
        mark = len(logtext())
        admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, tile, script), 1.0)
        found = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % SMILEY_PID, logtext()[mark:])
        return int(found[-1]) if found else -1

    def stands(net):
        moves = re.findall(r"\[evt\] MOVE +net=%d -?\d+->(\d+)" % net, logtext())
        return int(moves[-1]) if moves else at[0 if net == host_net else 1]

    def since(count):
        return dialog_nodes(host)[count:]

    # The second player walks off and uses the scenery there, which opens nothing.
    second.send("mv %d 0" % (at[1] + 12), 8.0)
    scenery = sorted((hex_distance(t, at[1] + 12), n) for n, p, t, e in snapshot_objects(second)
                     if (p >> 24) == 2 and t >= 0 and e == 0)[:6]
    used = False
    for _distance, net in scenery:
        second.send("use %d" % net, 5.0)
        used = "interact FIRE use netId=%d" % net in logtext()
        if used:
            break
    check("the second player used a piece of scenery", used, "%s" % scenery)
    count = len(dialog_nodes(host))
    spawn(at[0] + 2, GREETER_SCRIPT)
    time.sleep(7.0)
    page = since(count)[:1]
    fixed("a greeter who stops the host is the host's to answer",
          bool(page) and page[0][1] == host_net,
          "page names %s; host %d, second %d" % (page[0][1] if page else None, host_net, second_net))
    for client in (host, second):
        client.send("dend", 1.5)

    # A second talk, asked for while the first is open.
    admin("gvar %d 3" % GVAR_SMILEY, 0.3)
    npc = spawn(at[0] - 2, SMILEY_SCRIPT)
    second.send("talk %d" % npc, 9.0)  # walks up to him, and stays there
    second.send("dend", 2.0)
    told = lambda: len([1 for text, _who, _ch in second.console() if "Please wait" in text])
    lines = told()
    host.send("talk %d" % npc, 9.0)
    check("the other player is told why the world stands", told() > lines, "%d then %d" % (lines, told()))
    second.send("talk %d" % npc, 3.0)
    count = len(dialog_nodes(host))
    host.send("dend", 5.0)
    page = since(count)[:1]
    fixed("the second player's talk, asked during the host's, opens for the second player",
          bool(page) and page[0][1] == second_net,
          "page names %s" % (page[0][1] if page else None))
    for client in (host, second):
        client.send("dend", 1.5)

    # The player who is talking dies: the world goes on.
    count = len(dialog_nodes(host))
    host.send("talk %d" % npc, 4.0)
    check("the host is in a conversation", bool(since(count)) and since(count)[0][1] == host_net,
          "%d pages" % len(since(count)))
    ends = len(second.events(EVENT_DIALOG_END))
    admin("kill 0", 3.0)
    clock = second.sim_times()[-1]
    time.sleep(3.0)
    fixed("the conversation of a player who died is closed and the world goes on",
          len(second.events(EVENT_DIALOG_END)) > ends and second.sim_times()[-1] > clock,
          "clock %d then %d, %d new ends" % (clock, second.sim_times()[-1], len(second.events(EVENT_DIALOG_END)) - ends))
    second.send("dend", 1.5)

    # Somebody stops the living player while the host lies dead.
    count = len(dialog_nodes(second))
    second.send("mv %d 0" % (at[1] - 6), 8.0)  # away from everybody else
    spawn(stands(second_net) + 2, GREETER_SCRIPT)
    time.sleep(7.0)
    page = dialog_nodes(second)[count:][:1]
    fixed("a greeter's talk goes to the living player while the host is dead",
          bool(page) and page[0][1] == second_net, "page names %s" % (page[0][1] if page else None))
    ends = len(second.events(EVENT_DIALOG_END))
    second.send("dsay 0", 2.0)
    second.send("dend", 2.0)
    fixed("and that player can answer it and close it",
          bool(page) and "control dsay dropped" not in logtext().split("admin spawn")[-1]
          and len(second.events(EVENT_DIALOG_END)) > ends, "%d new ends" % (len(second.events(EVENT_DIALOG_END)) - ends))
    shutdown()


MIRIA_PID, GVAR_MIRIA_STAGE, GVAR_MARRIED = 164, 291, 6


def prove_wedding():
    # Player 2 marries Miria in Modoc. She joins from her own heartbeat, where nobody is acting,
    # so she went to player 1; and the ceremony's fades were handed to different players.
    boot("modmain.map")
    host, second = two_players()
    second_net = net_of_slot(1)
    admin("stat 1 ch 10", 0.3)
    before = len(host.events(EVENT_SNAPSHOT_OBJECT))
    tiles = [(net, tile) for net, pid, tile, _elev in snapshot_objects(host) if pid == (0x01000000 | MIRIA_PID)]
    miria, at = tiles[-1] if tiles else (-1, -1)
    check("Miria is in Modoc", miria > 0, "net %d tile %d" % (miria, at))
    for offset in (1, -1, 200, -200, 201, -201, 199, -199):
        admin("place 1 %d" % (at + offset), 0.5)
        second.send("talk %d" % miria, 4.0)
        if dialog_nodes(second):
            break
    talk_answers = [0, 0, 2, 0, 0]
    for pick in talk_answers:
        second.send("dsay %d" % pick, 1.5)
    until = time.time() + 240
    while time.time() < until and "Miria pid=" not in admin("party", 0.3):
        time.sleep(2.0)
    time.sleep(3.0)
    stage = admin("gvar %d" % GVAR_MIRIA_STAGE, 0.3).strip()
    party = admin("party", 0.5)
    row = re.findall(r"Miria pid=%d .*owner=(-?\d+)" % MIRIA_PID, party)
    check("player 2 and Miria are married and she is in the party",
          "= 1" in admin("gvar %d" % GVAR_MARRIED, 0.3) and bool(row), "%s; %s" % (stage[:40], party.strip()[-90:]))
    fixed("she is her husband's companion", bool(row) and row[-1] == "1", "owner %s" % row)
    dark, lit_wrong, fades = set(), [], 0
    order = []
    data = bytes(second.buf)
    pos = 10
    while pos + 18 <= len(data):
        length = struct.unpack_from("<I", data, pos + 8)[0]
        payload = data[pos + 18:pos + 18 + length]
        pos += 18 + length
        ep = 0
        while ep + 4 <= len(payload):
            etype, _flags, elen = struct.unpack_from("<BBH", payload, ep)
            if etype in (EVENT_FADE_OUT, EVENT_FADE_IN):
                order.append((etype, struct.unpack_from("<i", payload, ep + 4)[0]))
            ep += 4 + elen
    for etype, net in order:
        if etype == EVENT_FADE_OUT:
            dark.add(net)
            fades += 1
        elif net in dark:
            dark.discard(net)
        else:
            lit_wrong.append(net)
    fixed("every screen the ceremony blacks out is the one it lights again",
          fades > 0 and not dark and not lit_wrong,
          "%s (20 out, 21 in; players %d and %d)" % (order, net_of_slot(0), second_net))
    shutdown()


GRUTHAR_SCRIPT, GVAR_DEATHCLAWS, GVAR_VAULT13_CLOCK = 218, 350, 630


def prove_gruthar():
    # add_timer_event(dude_obj): only the first player has a script to take it, so after the
    # second player reports the computer fixed, the later attack on Vault 13 never came.
    boot("vault13.map")
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=1 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, GRUTHAR_SCRIPT), 1.5)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % SMILEY_PID, logtext()[mark:])
    npc = int(spawned[-1]) if spawned else -1
    host.send("dend", 2.0)  # he stops whoever he sees first

    def reach():
        # He walks about, and a walk up to him can end short.
        count = len(dialog_nodes(second))
        for _ in range(5):
            second.send("talk %d" % npc, 8.0)
            if len(dialog_nodes(second)) > count:
                return True
        return False

    reach()  # they meet
    # Spoken to from a few steps away he still comes over and starts a talk of his own
    # (bugs/140), so close that one too. An open talk stops the clock this waits for.
    for _ in range(3):
        second.send("dend", 2.5)
    admin("gvar %d 3" % GVAR_DEATHCLAWS, 0.3)
    reach()  # the computer is fixed
    for _ in range(2):
        second.send("dsay 0", 1.5)
    second.send("dend", 3.0)
    state = admin("gvar %d" % GVAR_DEATHCLAWS, 0.5)
    check("Gruthar heard it from the second player", "= 7" in state, state.strip()[:60])
    clock = admin("gvar %d" % GVAR_VAULT13_CLOCK, 0.5)
    fixed("the clock for what happens to Vault 13 later is running",
          "= 0" not in clock and "=" in clock, clock.strip()[:60])
    shutdown()


def prove_kills():
    # The character sheet's Kills list: the server counts, and no client was ever told.
    # The same run checks the world's id, which a client names its automap file by.
    KILL_COUNTS, SERVER_INFO = 81, 80

    def totals(client):
        bodies = client.events(KILL_COUNTS)
        if not bodies:
            return None
        return sum(struct.unpack_from("<%di" % struct.unpack_from("<H", bodies[-1], 0)[0], bodies[-1], 2))

    def world(client):
        bodies = client.events(SERVER_INFO)
        if not bodies:
            return None
        n = struct.unpack_from("<H", bodies[-1], 0)[0]
        return bytes(bodies[-1][2 + n:]).hex()

    boot("arcaves.map")  # nobody near the entrance to join the fight
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("xp 0 60000", 1.0)  # hit points to stand the fight
    admin("stat 0 st 10", 0.3)
    first_world = world(host)
    start = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    mark = len(logtext())
    admin("spawn %s 1 %d" % (RAIDER, start + 1), 1.0)
    spawned = re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454", logtext()[mark:])
    raider = int(spawned[-1]) if spawned else -1

    def raider_field(name):
        values = [f[name] for body in host.events(EVENT_OBJECT_DELTA)
                  for net, f in [delta_fields(body)] if net == raider and name in f]
        return values[-1] if values else None

    # The raider hits far harder than a new character: leave it a few hit points first.
    for _ in range(16):
        hp = raider_field("hp")
        if hp is not None and hp <= 2:
            break
        admin("cdamage %d" % (10 if hp is None or hp > 14 else 5 if hp > 5 else 3), 1.5)
    host.send("cstart", 3.0)
    wait_for_turn_of(host, 0, {})
    dead = False
    for _attempt in range(6):
        dead = bool((raider_field("results") or 0) & DAM_DEAD)
        if dead:
            break
        admin("crithit 0", 0.1)
        host.send("cattack %d" % raider, 3.0)
        dead = bool((raider_field("results") or 0) & DAM_DEAD)
        if dead:
            break
        host.send("cendturn", 0.5)
        wait_for_turn_of(host, 0, {})
    print("raider hp %s results %s" % (raider_field("hp"), raider_field("results")))
    print([t for t, _a, _c in host.console()][-8:])
    check("the host killed a raider", raider > 0 and dead)
    host.send("cendcombat", 3.0)
    counted = totals(host)
    fixed("the host's client is told of the kill", counted == 1, "kills told: %s" % counted)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    fixed("a player who joins later is told too", totals(second) == 1, "kills told: %s" % totals(second))
    for _ in range(4):  # a save is refused while the fight is still open
        host.send("cendcombat", 2.0)
        said = admin("save 1", 4.0)
        print("save:", said[:120])
        if "wrote slot" in said:
            break
    shutdown()

    boot("", load_slot=1)
    again = Client("Tester")
    time.sleep(2.5)
    again.send("login Tester", 4.0)
    fixed("and after the save is loaded", totals(again) == 1, "kills told: %s" % totals(again))
    fixed("the loaded save is the same world", first_world is not None and world(again) == first_world,
          "%s then %s" % (first_world, world(again)))
    shutdown()

    boot("arvillag.map")
    other = Client("Tester")
    time.sleep(2.5)
    other.send("login Tester", 4.0)
    fixed("a new game is another world", world(other) is not None and world(other) != first_world,
          "%s then %s" % (first_world, world(other)))
    shutdown()


def actor_tile(slot):
    return int(re.findall(r"\[actors\] srv slot=%d obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)" % slot, logtext())[-1])


def prove_townexit():
    # Some edges of an encounter map lead to the "town map" (-1) instead of the world map
    # (-2). The server had no town map, so stepping there did nothing.
    DESERT_GRID = 27755  # a town-map exit hex on map 1
    boot("arvillag.map")
    host, _second = two_players()
    admin("entermap 1", 9.0)
    at = last_tiles(host).get(net_of_slot(0), (20100,))[0]
    admin("place 0 %d" % (DESERT_GRID + 3), 1.0)
    mark = len(logtext())
    host.send("mv %d 1" % DESERT_GRID, 8.0)
    opened = "[wmsrv] driver enter" in logtext()[mark:]
    fixed("an exit marked town map opens the world map", opened, "started at %d" % at)
    if opened:
        host.send("wmenter", 8.0)
        check("and the party can go on from there", "[wmsrv] entered map=" in logtext()[mark:], "")
    shutdown()


LIFT_MAP, LIFT_CAR = 28, 19722  # an elevator between floors of one map


def elevator_offer(client, slot):
    """Walk player `slot` into the elevator. True when its panel is offered."""
    admin("place %d %d" % (slot, LIFT_CAR + 2), 1.0)
    mark = len(logtext())
    for tile in (LIFT_CAR, LIFT_CAR + 1, LIFT_CAR - 1, LIFT_CAR + 200, LIFT_CAR - 200):
        client.send("mv %d 0" % tile, 3.0)
        if "offered to slot %d" % slot in logtext()[mark:]:
            return True
    return False


def prove_rideparty():
    # A ride within one map left the other players' companions on the old floor, and a
    # panel left open could move the party long after the rider had walked away.
    boot("arvillag.map")
    host, second = two_players()
    admin("entermapat %d %d" % (LIFT_MAP, LIFT_CAR + 1000), 9.0)
    admin("spawn 0x01000059 1 %d 9" % (actor_tile(1) + 2), 1.5)
    admin("partyadd 89 1", 1.0)
    offered = elevator_offer(host, 0)
    check("the host walks into the elevator and is offered its panel", offered, "")
    host.send("elev 2", 4.0)
    tile, elev, _owner = companion_row()
    fixed("the other player's companion rode along", elev == 2, "companion on floor %s" % elev)
    admin("entermapat %d %d" % (LIFT_MAP, LIFT_CAR + 1000), 9.0)
    offered = elevator_offer(host, 0)
    admin("place 0 %d" % (LIFT_CAR + 3000), 1.0)
    mark = len(logtext())
    host.send("elev 2", 3.0)
    fixed("a floor picked after walking away is refused",
          offered and "control elev refused" in logtext()[mark:] and "control elev slot=0" not in logtext()[mark:], "")
    offered = elevator_offer(host, 0)
    admin("kill 0", 1.0)
    mark = len(logtext())
    host.send("elev 2", 3.0)
    fixed("and so is one picked by a dead rider", offered and "control elev refused" in logtext()[mark:], "")
    shutdown()


PERK_PATHFINDER, SKILL_OUTDOORSMAN = 43, 17


def trip_ticks(with_perk):
    """Game time one walk on the world map takes, with the SECOND player a Pathfinder or not."""
    boot("arvillag.map")
    host, second = two_players()
    if with_perk:
        admin_lines(["stat 1 en 10", "stat 1 in 10", "partyxp 0 1000000", "sp 1 200"]
                    + ["skillup 1 %d" % SKILL_OUTDOORSMAN] * 40, 0.0)
        admin("perkpick 1 %d" % PERK_PATHFINDER, 0.5)
    ticks = lambda: [struct.unpack_from("<I", body, 2)[0] for body in host.events(EVENT_WORLD_DELTA)
                     if struct.unpack_from("<H", body, 0)[0] & 1]
    admin("entermap 0", 1.0)
    wait_for_log("[wmsrv] driver enter", 0, 20)
    time.sleep(2.0)
    before = ticks()[-1]
    host.send("wmmove 215 122", 1.0)
    last, until = 0, time.time() + 40
    while time.time() < until and ticks()[-1] != last:
        last = ticks()[-1]
        time.sleep(3.0)
    picked = "perk=%d rc=0" % PERK_PATHFINDER in logtext()
    shutdown()
    return last - before, picked


def prove_travelperk():
    # Pathfinder, Scout and the other travel perks were read off the first player alone.
    plain, _ = trip_ticks(False)
    quick, picked = trip_ticks(True)
    check("the second player takes Pathfinder", picked, "")
    fixed("and the party travels faster for it", 0 < quick < plain * 0.85, "%d ticks without, %d with" % (plain, quick))


def prove_askladder():
    # "Ask before leaving" only watched exit grids: a ladder to another map took everybody.
    boot("arvillag.map", extra={"F2_SERVER_ASK_EXIT": "1"})
    host, second = two_players()
    admin("entermap %d" % MODSHIT, 8.0)
    ladder = [net for net, pid, _t, _e, _f in snapshot_rows(second) if pid == LADDER_PID][-1]
    maps = lambda: len(second.events(EVENT_MAP_TRANSITION))

    def climb():
        asked, before = len(host.events(EVENT_PROMPT_ASK)), maps()
        second.send("use %d" % ladder, 0.5)
        until = time.time() + 25
        while time.time() < until and len(host.events(EVENT_PROMPT_ASK)) == asked and maps() == before:
            time.sleep(0.3)
        fresh = host.events(EVENT_PROMPT_ASK)[asked:]
        time.sleep(2.0)
        return before, (struct.unpack_from("<ii", fresh[-1], 0)[1] if fresh else None)

    before, prompt = climb()
    fixed("climbing a ladder out of the map asks the others first", prompt is not None and maps() == before,
          "question %s" % prompt)
    if prompt is not None:
        host.send("answer %d 0" % prompt, 3.0)
        check("a no keeps the party where it is", maps() == before and "answered NO" in logtext(), "")
        time.sleep(3.0)
        before, prompt = climb()
        host.send("answer %d 1" % (prompt or 0), 6.0)
        check("a yes takes everybody up", prompt is not None and maps() == before + 1,
              "question %s, map changes %d" % (prompt, maps() - before))
    shutdown()


EVENT_PARTY_WIPE_LINE = "PARTY WIPE"


def prove_rigblows():
    # The oil rig's countdown ran out, the explosion played every thirty seconds and nobody
    # died. The server does not end the game, so the party dies and the last save is loaded.
    boot("encdet.map")
    host, second = two_players()
    admin("save 1", 2.0)
    mark = len(logtext())
    admin("gvar 498 1", 0.5)
    until = time.time() + 75
    while time.time() < until and EVENT_PARTY_WIPE_LINE not in logtext()[mark:]:
        for client in (host, second):
            client.send("movdone", 0.2)
        time.sleep(1.0)
    fixed("when the countdown is over the party dies", EVENT_PARTY_WIPE_LINE in logtext()[mark:], "")
    if not expect_defect:
        until = time.time() + 60
        while time.time() < until and "party wipe -> reload slot" not in logtext()[mark:]:
            for client in (host, second):
                client.send("movdone", 0.2)
                client.send("wipeack", 0.2)
            time.sleep(1.0)
        time.sleep(3.0)
        check("and the last save is loaded", "party wipe -> reload slot" in logtext()[mark:], "")
    shutdown()


DRAGON_PID, LOPAN_PID = 0x01000114, 0x01000115


def duel_start(master, *picks):
    """The second player challenges one of San Francisco's two masters. Returns both clients
    and a function giving (what the host carries, what the challenger carries)."""
    boot("sfchina.map", extra={"F2_SERVER_PACE_MS": "25"})
    host, second = two_players()
    host_net, second_net = net_of_slot(0), net_of_slot(1)
    host.net, second.net = host_net, second_net
    admin_lines(["stat 1 lk 1", "giveto 1 40", "giveto 1 7", "giveto 0 41"], 0.3)
    net, tile = [(n, t) for n, pid, t, _e in snapshot_objects(host) if pid == master][-1]
    admin("place 0 %d" % (tile + 6), 0.5)
    admin("place 1 %d" % (tile + 2), 0.5)
    for _try in range(8):
        nodes = len(dialog_nodes(second))
        second.send("talk %d" % net, 3.0)
        if len(dialog_nodes(second)) > nodes:
            break
        time.sleep(3.0)
    for text in ("challenge",) + picks:
        options = dialog_nodes(second)[-1][3]
        second.send("dsay %d" % [i for i, o in enumerate(options) if text in o.lower()][0], 3.0)
    time.sleep(4.0)
    return host, second, lambda: (pack_pids(host, host_net) or [], pack_pids(second, second_net) or [])


def prove_duel():
    # The Dragon's and Lo Pan's duels put the challenger's things away and gave them back to
    # whoever stood closest, or, when the challenger died or left, to nobody.
    for name, master in (("the Dragon", DRAGON_PID), ("Lo Pan", LOPAN_PID)):
        # A test of skills, which the second player loses by only ever ending their turn.
        host, second, packs = duel_start(master, "test of skills", "begin")
        check("%s: the challenger's things are put away for the fight" % name, SPEAR not in packs()[1], str(packs()))
        until = time.time() + 100
        held = []
        while time.time() < until and SPEAR not in packs()[0] + packs()[1]:
            order = held = turn_starts(second)
            if order and order[-1] in (host.net, second.net):
                (second if order[-1] == second.net else host).send("cendturn", 0.1)
            time.sleep(1.0)
        turns = held  # the turns seen while the things were still away
        fixed("%s: the one watching has no turn in it" % name, second.net in turns and host.net not in turns,
              "challenger %d turns, watcher %d" % (turns.count(second.net), turns.count(host.net)))
        fixed("%s: when it is over they are the challenger's again" % name,
              SPEAR in packs()[1] and SPEAR not in packs()[0], "host %s, challenger %s" % packs())
        shutdown()

    # A fight to the finish, and the challenger dies.
    host, second, packs = duel_start(DRAGON_PID, "finish", "remove")
    admin("kill 1", 3.0)
    fixed("a challenger who dies has their things with the body", SPEAR in packs()[1], str(packs()))
    shutdown()

    # The same, and the challenger leaves the game.
    host, second, packs = duel_start(DRAGON_PID, "finish", "remove")
    mark = len(logtext())
    second.close()
    time.sleep(3.0)
    fixed("and one who leaves takes them along", "gives the things back" in logtext()[mark:], "")
    shutdown()


def prove_dupkick():
    boot("arvillag.map")
    host, second = two_players()
    mark = len(logtext())
    third = socket.create_connection(("127.0.0.1", port), timeout=60)
    third.sendall(("login Tester" + NL).encode())
    third.shutdown(socket.SHUT_WR)  # logs in and hangs up in the same beat
    time.sleep(3.0)
    alive = srv.poll() is None
    fixed("a second login of a name in play, closed at once, leaves the server running", alive,
          "exit code %s" % srv.poll())
    if alive:
        second.send("say still here", 2.0)
        host.send("say me too", 2.0)
    said = logtext()[mark:]
    fixed("both players are still connected and heard",
          "control say slot=1" in said and "control say slot=0" in said)
    third.close()


def prove_oldjourney():
    # Bug 148: everybody dies, and the party woke up in the newest save on disk even when that
    # save belonged to a journey they had left by loading an older one, or to another world.
    def wipe():
        """kills both players, returns the line that says where the party went"""
        mark = len(logtext())
        admin("kill 0")
        admin("kill 1")
        until = time.time() + 45
        while time.time() < until:
            for client in clients:
                client.send("wipeack", 0.2)
            said = re.findall(r"party wipe(?: -> reload slot \d+|: There is no save)", logtext()[mark:])
            if said:
                time.sleep(4.0)
                return said[0]
        return "nothing"

    boot("arvillag.map")
    clients = two_players()
    admin("save 1 where-we-go-on", 2.0)
    admin("save 2 given-up", 2.0)
    shutdown()

    boot("arvillag.map", load_slot=1)
    clients = two_players()
    went = wipe()
    fixed("a server started from an older save goes back to that save", went.endswith("slot 1"), went)
    admin("save 3 also-given-up", 2.0)
    admin("load 1", 5.0)
    went = wipe()
    fixed("after loading an older save the party goes back to that save", went.endswith("slot 1"), went)
    if not expect_defect:
        time.sleep(1.5)
        admin("save 4 newer", 2.0)
        went = [wipe() for _ in range(3)]
        check("a save made since then counts, twice", all(w.endswith("slot 4") for w in went[:2]), str(went))
        check("the third time it is the save they started from", went[2].endswith("slot 1"), str(went))
    shutdown()

    boot("arvillag.map", load_slot=0, extra={"F2_SERVER_MAP": "arvillag.map"})  # a new world, old saves on disk
    clients = two_players()
    went = wipe()
    fixed("a new world does not wake up in an old one", went.endswith("no save"), went)
    if not expect_defect:
        life = [(player_row(net_of_slot(q)) or [0] * 11)[10] for q in (0, 1)]
        check("both got up where they fell", all(hp > 0 for hp in life), str(life))
    shutdown()


def prove_wipesave():
    boot("arvillag.map", extra={"F2_AUTOSAVE_SECS": "15"})
    host, second = two_players()
    admin("save 1 before-the-fight")
    until = time.time() + 30
    while "autosave -> slot" not in logtext() and time.time() < until:
        time.sleep(0.5)
    time.sleep(2.0)
    mark = len(logtext())
    admin("kill 0")
    admin("kill 1")
    reply = admin("save 2 everybody-dead")
    check("the party wipe is announced", "party wipe announced" in logtext()[mark:])
    fixed("the operator cannot save a party that is all dead",
          "admin save slot 2 ok" not in logtext()[mark:], reply[:120])
    until = time.time() + 45
    while "party wipe -> reload" not in logtext()[mark:] and time.time() < until:
        time.sleep(0.5)
    time.sleep(4.0)
    after = logtext()[mark:]
    check("the party is sent back to a save", "party wipe -> reload slot" in after)
    fixed("no autosave of the dead party is written while the death screens are up",
          "autosave -> slot" not in after.split("party wipe -> reload")[0])
    fixed("the save it goes back to has somebody alive", "Nobody was alive" not in after)
    shutdown()

    # No save at all: the party still has to get up.
    boot("arvillag.map")
    host, second = two_players()
    mark = len(logtext())
    admin("kill 0")
    admin("kill 1")
    until = time.time() + 45
    while "gets back up" not in logtext()[mark:] and time.time() < until:
        time.sleep(0.5)
    check("with no save at all the party gets back up", "gets back up" in logtext()[mark:])


def slot_path(n, name=""):
    return os.path.join(gamedir, "data", "SAVEGAME", "SLOT%02d" % n, name)


def slot_files(n):
    found = {}
    for entry in os.listdir(slot_path(n)):
        path = slot_path(n, entry)
        if os.path.isfile(path):
            found[entry.lower()] = open(path, "rb").read()
    return found


def prove_failsave():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("save 3 manual")
    host.send("quicksave", 3.0)
    before = {n: slot_files(n) for n in (3, 16)}
    check("there is a manual save and a quicksave to lose", all("save.dat" in before[n] for n in (3, 16)))
    for n in (3, 16):
        os.remove(slot_path(n, "ce.sav"))
        os.mkdir(slot_path(n, "ce.sav"))  # the last file of a save cannot be written
    mark = len(logtext())
    admin("save 3 again", 2.0)
    host.send("quicksave", 3.0)
    said = logtext()[mark:]
    check("both writes failed", "admin save slot 3 FAILED" in said and "quicksave -> slot 16 FAILED" in said)
    for n, what_save in ((3, "manual save"), (16, "quicksave")):
        now = slot_files(n)
        lost = [name for name in before[n] if name != "ce.sav" and now.get(name) != before[n][name]]
        fixed("a save that fails to write leaves the old %s as it was" % what_save, not lost,
              "changed or gone: %s" % lost)
    for n in (3, 16):
        os.rmdir(slot_path(n, "ce.sav"))

    # A good save over a slot drops what the older one left there.
    open(slot_path(16, "zzstale.SAV"), "wb").write(b"old map")
    time.sleep(1.5)
    host.send("quicksave", 3.0)
    names = sorted(slot_files(16))
    check("a good save leaves no stale map or backup files",
          "save.dat" in names and "zzstale.sav" not in names
          and not [n for n in names if n.endswith((".bak", ".tmp"))], str(names))

    # A crash in the middle of a save: the old files under their backup names, half a new
    # save beside them, no SAVE.DAT yet.
    admin("save 4 crash-test")
    good = slot_files(4)
    for name in os.listdir(slot_path(4)):
        if name.lower().endswith((".sav", ".dat")):
            os.rename(slot_path(4, name), slot_path(4, name.rsplit(".", 1)[0] + ".BAK"))
    for proto in glob.glob(slot_path(4, os.path.join("proto", "*", "*.pro"))):
        os.rename(proto, proto[:-4] + ".prb")
    open(slot_path(4, "SAVE.TMP"), "wb").write(b"half a save")
    open(slot_path(4, "zzhalf.SAV"), "wb").write(b"half a map")
    mark = len(logtext())
    admin("load 4", 6.0)
    now = slot_files(4)
    fixed("a save cut off by a crash is put back and loads", "reload slot 4 ok" in logtext()[mark:]
          and now.get("save.dat") == good["save.dat"] and "zzhalf.sav" not in now, str(sorted(now)))


def prove_pendinglogin():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    host.send("cstart", 3.0)
    first = Client("Newbie")
    time.sleep(2.0)
    first.send("login Newbie", 2.0)
    first.close()
    time.sleep(1.0)
    again = Client("Newbie again")
    time.sleep(2.0)
    again.send("login Newbie", 2.0)
    mark = len(logtext())
    host.send("cendcombat", 6.0)
    host.send("cendturn", 4.0)
    check("the fight ended and the new player was spawned", "SPAWNED" in logtext()[mark:])
    again.send("say hello", 3.0)
    fixed("the connection that is still there gets the character", "control say slot=1" in logtext()[mark:])


def prove_claimowned():
    boot("arvillag.map")
    nameless = Client("nameless")
    time.sleep(2.5)
    nameless.send("claim", 3.0)
    check("on a world with no accounts a bare claim still gets a character",
          "control claimed by session" in logtext())
    shutdown()

    boot("arvillag.map", extra={"F2_REQUIRE_TOKEN": "1"})
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester secretA", 3.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother secretB", 4.0)
    second.close()
    host.close()
    time.sleep(4.0)
    mark = len(logtext())
    stranger = Client("Stranger")
    time.sleep(2.5)
    stranger.send("claim", 2.0)
    stranger.send("claim 1", 2.0)
    stranger.send("say who am i", 2.0)
    fixed("claim does not hand out a character that belongs to a name",
          "control claimed by session" not in logtext()[mark:] and "control say" not in logtext()[mark:])


def prove_flood():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    count = len(host.sim_times())
    time.sleep(5.0)
    quiet = len(host.sim_times()) - count
    bad = socket.create_connection(("127.0.0.1", port), timeout=60)
    stop = threading.Event()

    def swallow():
        try:
            while bad.recv(65536):
                pass
        except Exception:
            pass

    def pour():
        chunk = b"x\n" * 32768
        try:
            while not stop.is_set():
                bad.sendall(chunk)
        except Exception:
            pass

    threading.Thread(target=swallow, daemon=True).start()
    threading.Thread(target=pour, daemon=True).start()
    time.sleep(2.0)
    count = len(host.sim_times())
    time.sleep(5.0)
    flooded = len(host.sim_times()) - count
    stop.set()
    fixed("the game goes on while one connection floods it", quiet > 0 and flooded > quiet // 2,
          "frames in 5 s: %d quiet, %d flooded" % (quiet, flooded))
    bad.close()


def prove_perkdrop():
    boot("arvillag.map")
    host, second = two_players()
    admin("xp 1 200000", 3.0)
    admin("stat 1 in 8", 0.5)  # Educated needs Intelligence 6
    second.send("sheetopen", 1.0)
    mark = len(logtext())
    second.send("perkpick 51", 2.0)  # Tag!, which owes a fourth tag
    check("Tag! is taken and owes its choice", "perk=51 rc=0 pending=1" in logtext()[mark:])
    admin("save 4 mid-choice")
    second.close()
    time.sleep(4.0)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    mark = len(logtext())
    second.send("sheetopen", 1.0)
    second.send("perkpick 18", 2.0)  # Educated
    fixed("after a disconnect in the middle of a Tag!, perks can be picked again",
          "perk=18 rc=0" in logtext()[mark:])
    shutdown()

    boot(None, load_slot=4)
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)
    row = sheet(1)
    mark = len(logtext())
    second.send("sheetopen", 1.0)
    second.send("perkpick 51", 2.0)
    fixed("a save made in the middle of a Tag! gives the pick back after a restart",
          "perk=51 rc=0 pending=1" in logtext()[mark:], row[:200])
    second.send("tagpick -1", 1.0)


def prove_wmclamp():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("entermap 0", 5.0)
    mark = len(logtext())
    seen = []
    for target in ("300 -100000", "-100000 300", "-100000 -100000"):
        for _ in range(3):
            host.send("wmmove " + target, 4.0)
            host.send("encdecline", 1.0)
    seen = [(int(x), int(y), int(dx), int(dy)) for x, y, dx, dy in
            re.findall(r"\[worldmap\] SEND state pos=(-?\d+),(-?\d+) dst=(-?\d+),(-?\d+)", logtext()[mark:])]
    check("the party set off on the world map", len(seen) > 0)
    fixed("a destination off the map is pulled back onto it",
          seen != [] and all(v >= 0 for row in seen for v in row),
          "lowest x, y, dst x, dst y: %s" % (tuple(map(min, zip(*seen))) if seen else None,))


def command_answers(address):
    try:
        s = socket.create_connection((address, cmdport), timeout=3)
    except OSError:
        return False
    s.close()
    return True


def prove_cmdlocal():
    boot("arvillag.map")
    check("the command port answers on 127.0.0.1", command_answers("127.0.0.1"))
    # 127.0.0.2 is this computer too, but only a port open on every address answers there.
    fixed("by default it is not open on other addresses", not command_answers("127.0.0.2"))
    shutdown()
    boot("arvillag.map", extra={"F2_SERVER_CMD_ADDR": "0.0.0.0"})
    check("F2_SERVER_CMD_ADDR=0.0.0.0 opens it", command_answers("127.0.0.2"))


def prove_powercut():
    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("save 4 the-old-world", 2.0)
    admin("save 5 another", 2.0)
    good = slot_files(4)
    shutdown()

    # Slot 4 as a power cut in the middle of a save leaves it: the old files under their
    # backup names, some of a new save beside them, no SAVE.DAT.
    for name in os.listdir(slot_path(4)):
        if name.lower().endswith((".sav", ".dat")):
            os.rename(slot_path(4, name), slot_path(4, name.rsplit(".", 1)[0] + ".BAK"))
    for proto in glob.glob(slot_path(4, os.path.join("proto", "*", "*.pro"))):
        os.rename(proto, proto[:-4] + ".prb")
    open(slot_path(4, "SAVE.TMP"), "wb").write(b"half a save")
    open(slot_path(4, "zzhalf.SAV"), "wb").write(b"half a map")

    boot(None, load_slot=5)  # another slot: nothing asks for slot 4
    now = slot_files(4)
    fixed("starting the server puts a cut-off save back, whatever it loads",
          now.get("save.dat") == good["save.dat"] and "zzhalf.sav" not in now and "save.tmp" not in now,
          str(sorted(now)))
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    mark = len(logtext())
    admin("load 4", 6.0)
    fixed("and the old world is there", "reload slot 4 ok" in logtext()[mark:])


def prove_staleback():
    import stat

    def newest():
        data = open(slot_path(4, "SAVE.DAT"), "rb").read() if os.path.exists(slot_path(4, "SAVE.DAT")) else b""
        return [name for name in ("alpha-save", "bravo-save", "charlie-save", "delta-save") if name.encode() in data]

    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    admin("save 4 alpha-save", 2.0)

    # A save copied back from a backup disc is read-only, and so is the backup made of it.
    for name in os.listdir(slot_path(4)):
        if os.path.isfile(slot_path(4, name)):
            os.chmod(slot_path(4, name), stat.S_IREAD)
    admin("save 4 bravo-save", 2.0)
    out = admin("save 4 charlie-save", 2.0)
    fixed("a read-only save in the slot does not stop the saves after it", newest() == ["charlie-save"],
          "%s, %s" % (out.strip()[-60:], newest()))

    for name in os.listdir(slot_path(4)):  # nothing read-only may be left for the next check
        if os.path.isfile(slot_path(4, name)):
            os.chmod(slot_path(4, name), stat.S_IREAD | stat.S_IWRITE)

    # A backup file another program holds open cannot be deleted at all (Windows).
    if os.name == "nt":
        open(slot_path(4, "SAVE.BAK"), "wb").write(open(slot_path(4, "SAVE.DAT"), "rb").read().replace(b"charlie-save", b"alpha-save\0\0"))
        with open(slot_path(4, "SAVE.BAK"), "rb"):
            out = admin("save 4 delta-save", 2.0)
            fixed("one that cannot be deleted costs the new save, never the last good one",
                  "FAILED" in out and newest() == ["charlie-save"], "%s, %s" % (out.strip()[-60:], newest()))
        out = admin("save 4 delta-save", 2.0)
        fixed("and the slot works again afterwards", newest() == ["delta-save"], "%s, %s" % (out.strip()[-60:], newest()))


def prove_talkchat():
    # What anybody says while another player is in a conversation or a trade is read then,
    # not when it is over.
    def reads(client, text):
        return any(text in line[0] for line in client.console())

    boot("arvillag.map")
    host, second = two_players()
    h, b = two_nets()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, GREETER_SCRIPT), 1.0)
    time.sleep(7.0)
    check("the host is in a conversation", bool(dialog_nodes(host)))
    second.send("say said-by-the-one-waiting", 2.0)
    host.send("say said-by-the-one-talking", 2.0)
    fixed("chat arrives while a conversation is open",
          reads(host, "said-by-the-one-waiting") and reads(second, "said-by-the-one-talking"),
          "%s %s" % (reads(host, "said-by-the-one-waiting"), reads(second, "said-by-the-one-talking")))
    check("and the conversation is still open", dialog_nodes(host) and "control dend" not in logtext())
    host.send("dend", 3.0)

    host.send("talk %d" % b, 5.0)
    prompt = re.findall(r"trade INVITE prompt (\d+)", logtext())
    second.send("answer %s 1" % (prompt[-1] if prompt else 0), 3.0)
    second.send("say said-in-a-trade", 2.0)
    check("and while two players trade", reads(host, "said-in-a-trade"))


def prove_quitwait():
    # The operator's `quit` said "shutting down" and nothing happened as long as a
    # conversation was open or the party was on the travel map.
    def stops():
        until = time.time() + 12
        while time.time() < until and srv.poll() is None:
            time.sleep(0.5)
        return srv.poll() is not None

    boot("arvillag.map")
    host, second = two_players()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, GREETER_SCRIPT), 1.0)
    time.sleep(7.0)
    check("the host is in a conversation", bool(dialog_nodes(host)))
    admin("quit", 0.5)
    fixed("the operator's quit stops the server under a conversation", stops())
    shutdown()

    boot("arvillag.map")
    two_players()
    admin("entermap 0", 5.0)
    check("the server runs, with the party on the travel map", srv.poll() is None)
    admin("quit", 0.5)
    fixed("and on the travel map", stops())


def prove_itemscript():
    # An item with a script of its own (Dr. Henry's serum: pid 329, script 458) in the pack of
    # anybody but the first player lost it on the next map: "That does nothing."
    def scripts(slot):
        return re.findall(r"(\d+):(\d+)", admin("itemscript %d" % slot, 1.5))

    serum = ("329", "458")
    boot("arvillag.map")
    host, second = two_players()
    for slot in (0, 1):
        admin("itemscript %d 329 458" % slot, 1.0)
    check("both players carry a serum with its script", serum in scripts(0) and serum in scripts(1),
          "%s %s" % (scripts(0), scripts(1)))
    for index in (42, 78, 14):
        admin("entermap %d" % index, 4.0)
        admin("movdone", 0.3)
        admin("dend", 0.3)
    fixed("three maps on the second player's still has it", serum in scripts(1), str(scripts(1)))
    check("and the first player's", serum in scripts(0), str(scripts(0)))
    admin("save 3 with-serum", 2.0)
    admin("load 3", 8.0)
    fixed("after a save and a load too", serum in scripts(1) and serum in scripts(0), "%s %s" % (scripts(0), scripts(1)))
    second.close()
    time.sleep(2.0)
    admin("entermap 42", 4.0)
    admin("dend", 0.3)
    back = Client("Brother")
    time.sleep(2.0)
    back.send("login Brother", 4.0)
    fixed("and when they were away while the others changed maps", serum in scripts(1), str(scripts(1)))


def prove_abandoned():
    def said(client, text):
        return sum(1 for line in client.console() if text in line[0])

    def until(test, seconds):
        end = time.time() + seconds
        while not test() and time.time() < end:
            time.sleep(0.5)
        return test()

    def back(name):
        client = Client(name)
        time.sleep(2.5)
        client.send("login " + name, 1.0)
        return client

    boot("arvillag.map", extra={"F2_WIPE_ABANDONED_SECS": "45"})
    host, second = two_players()
    admin("save 1 both-alive", 2.0)
    mark = len(logtext())
    admin("kill 1")
    time.sleep(8.0)
    check("one dead player with a living one still here is no wipe",
          "PARTY WIPE" not in logtext()[mark:] and said(second, "the last save is loaded") == 0)

    host.close()  # the only one alive leaves; the body left behind is alive
    fixed("the dead are told who left and how long they have",
          until(lambda: said(second, "has left. Nobody is left to revive you") == 1, 10)
          and said(second, "in 45 seconds") == 1)
    reply = admin("save 2 too-late")
    fixed("saving is refused while it counts down", "everybody is dead" in reply, reply)
    host = back("Tester")
    fixed("somebody alive coming back stops it, and the dead are told",
          until(lambda: said(second, "The last save is not loaded") == 1, 10))
    time.sleep(45.0)
    check("and nothing reloads", "PARTY WIPE" not in logtext()[mark:])

    host.close()
    fixed("they are told again at 30 seconds",
          until(lambda: said(second, "loaded in 30 seconds") == 1, 30))
    fixed("if nobody comes back the party wipe runs",
          until(lambda: "reload slot 1 ok" in logtext()[mark:], 60)
          and "party wipe announced" in logtext()[mark:])
    time.sleep(2.0)
    mark = len(logtext())
    second.send("say back again", 2.0)
    fixed("and they play again", "control say slot=1" in logtext()[mark:]
          and "actor is dead" not in logtext()[mark:])

    # The dead player is the first to come back after everybody has gone.
    host = back("Tester")
    time.sleep(2.0)
    admin("kill 1", 2.0)
    second.close()
    time.sleep(1.0)
    host.close()
    time.sleep(3.0)
    mark = len(logtext())
    second = back("Brother")
    fixed("a dead player who comes back first is told what can be done",
          until(lambda: said(second, "A living teammate has to join and revive you") == 1, 15))
    time.sleep(55.0)
    fixed("and nothing reloads under them", "PARTY WIPE" not in logtext()[mark:]
          and "reload slot" not in logtext()[mark:]
          and said(second, "the last save is loaded") == 0
          and said(second, "A living teammate has to join") == 1)


def prove_geck():
    # Only the first player has a player script (obj_dude), which rewards the G.E.C.K.
    # and will not have it dropped. Both are the party's now.
    GECK, GVAR_GECK = 366, 629
    boot("arvillag.map")
    host, second = two_players()
    second_net = net_of_slot(1)
    maps = [5, 4]

    def gvar(index):
        return int(admin("gvar %d" % index, 0.3).split("=")[-1])

    def update():
        """A map update, which is when the script looks for the G.E.C.K."""
        admin("entermap %d" % maps[0], 6.0)
        maps.reverse()

    def xp():
        return [int(re.findall(r"\bxp (\d+)", sheet(slot))[0]) for slot in (0, 1)]

    def reward(who):
        admin("gvar %d 0" % GVAR_GECK, 0.3)
        before = xp()
        update()
        once = xp()
        update()
        ok = gvar(GVAR_GECK) == 1 and all(b - a >= 4000 for a, b in zip(before, once)) and xp() == once
        return ok, "%s: gvar 629 = %d, xp %s then %s then %s" % (who, gvar(GVAR_GECK), before, once, xp())

    admin("giveto 1 %d" % GECK, 0.5)
    fixed("the second player carries it: the party is rewarded, once", *reward("player 2"))
    second.send("invdrop %s 1" % pack_net(second, GECK), 1.5)
    fixed("the second player cannot drop it", pack_net(second, GECK) is not None)

    if pack_net(second, GECK) is None:
        admin("giveto 1 %d" % GECK, 0.5)
    second.close()
    time.sleep(3.0)
    admin("gvar %d 0" % GVAR_GECK, 0.3)
    update()
    fixed("a player who left with it still counts", gvar(GVAR_GECK) == 1, "gvar 629 = %d" % gvar(GVAR_GECK))
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 4.0)

    admin("giveto 0 %d" % GECK, 0.5)
    host.send("invdrop %s 1" % pack_net(host, GECK), 1.5)
    check("the first player cannot drop it either", pack_net(host, GECK) is not None)
    check("both carry it: rewarded once", *reward("both"))
    shutdown()


def prove_modself():
    # The Restoration Project reads Anna's diary with the player script, which only the
    # first player has. Run on the Restoration Project.
    ANNA_DIARY, GVAR_ANNA = 543, 35
    boot("arvillag.map")
    host, second = two_players()
    admin("giveto 1 %d" % ANNA_DIARY, 0.5)
    admin("gvar %d 0" % GVAR_ANNA, 0.3)
    second.send("useitem %d" % ANNA_DIARY, 3.0)
    state = admin("gvar %d" % GVAR_ANNA, 0.3)
    fixed("the second player read the diary", state.endswith("= 1"), state)
    shutdown()


def two_nets():
    return net_of_slot(0), net_of_slot(1)


def said_to(watcher, mark):
    return [(t, a) for t, a, _c in watcher.console()[mark:]]


def prove_useline():
    # What using something from the pack prints went to everyone, so all read "You ..." as
    # their own. The user reads it as written; the others under that player's name, and a
    # book tells them why the clock jumped.
    BOOK, FLARE = 80, 79
    boot("arvillag.map")
    host, second = two_players()
    h, b = two_nets()
    for pid in (BOOK, FLARE):
        admin("giveto 1 %d" % pid, 0.5)
    mark = len(host.console())
    second.send("useitem %d" % FLARE, 4.0)
    lines = said_to(host, mark)
    fixed("the flare's line is the user's alone, and the other reads it under the user's name",
          ("You light the flare.", b) in lines and ("Brother: You light the flare.", h) in lines
          and not any(a == 0 for _t, a in lines), repr(lines))
    mark = len(host.console())
    second.send("useitem %d" % BOOK, 6.0)
    lines = said_to(host, mark)
    fixed("the reader alone reads about the book",
          ("You read the book.", b) in lines and not any("You read" in t for t, a in lines if a != b), repr(lines))
    fixed("the other is told why time passed",
          ("Brother is reading. Time passes for everyone.", h) in lines, repr(lines))
    shutdown()


def prove_restparty():
    # "Rest until party healed" counted companions only, so it did nothing for a hurt player.
    boot("arvillag.map")
    host, second = two_players()

    def ask():
        # the game ticks (ten a second) that went by since the last request
        host.send("restopt 13", 8.0)
        times = [int(t) for t in re.findall(r"control restopt slot=0 .*kind=13 .*time=(\d+)", logtext())]
        return times[-1] - times[-2] if len(times) > 1 else times

    ask()  # nobody is hurt: this only reads the clock
    admin("kill 1", 1.0)
    out = admin("revive 1", 1.0)
    check("the second player is down to 1 hit point", "back at 1 HP" in out, out[:80])
    healed = ask()
    fixed("resting until the party is healed waits for the other player", healed > 36000, "%s ticks" % healed)
    if not expect_defect:
        again = ask()
        check("and then there is nobody left to wait for", again < 36000, "%s ticks" % again)
    admin("kill 1", 2.0)
    dead = ask()
    check("a dead player is not waited for", dead < 36000, "%s ticks" % dead)
    admin("revive 1", 1.0)
    second.close()
    time.sleep(4.0)
    gone = ask()
    check("a player who has left is not waited for", gone < 36000, "%s ticks" % gone)
    shutdown()


def prove_restbusy():
    # The clock could be run on, by resting or a book, under another player's conversation
    # or trade.
    BOOK = 80
    boot("arvillag.map")
    host, second = two_players()
    h, b = two_nets()
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin("giveto 1 %d" % BOOK, 0.5)
    admin("spawn 0x%08x 1 %d %d" % (SMILEY_PID, at + 2, GREETER_SCRIPT), 1.0)
    time.sleep(7.0)
    check("the host is in a conversation", bool(dialog_nodes(host)))

    mark = len(host.console())
    before = len(re.findall(r"control restopt ", logtext()))
    second.send("restopt 0", 4.0)
    second.send("useitem %d" % BOOK, 4.0)
    lines = said_to(host, mark)
    fixed("resting under another's conversation is refused, with why",
          ("You can't rest while Tester is talking.", b) in lines
          and len(re.findall(r"control restopt ", logtext())) == before, repr(lines))
    fixed("so is reading a book", ("You can't read while Tester is talking.", b) in lines, repr(lines))
    host.send("dend", 3.0)
    second.send("restopt 0", 4.0)
    check("once the talk is over resting works", len(re.findall(r"control restopt ", logtext())) > before)
    host.send("talk %d" % b, 5.0)
    prompt = re.findall(r"trade INVITE prompt (\d+)", logtext())
    second.send("answer %s 1" % (prompt[-1] if prompt else 0), 3.0)
    mark = len(host.console())
    host.send("restopt 0", 4.0)
    lines = said_to(host, mark)
    fixed("resting under a trade is refused", ("You can't rest while Brother is trading.", h) in lines, repr(lines))
    shutdown()
VAULT_DOOR_TILE = 19510


def audit_rows(client):
    """netId -> the 17 fields of every object, from a fresh state audit of the server's."""
    before = len(client.events(60))
    admin("audit", 1.0)
    rows = {}
    for body in client.events(60)[before:]:
        for index in range(struct.unpack_from("<H", body, 1)[0]):
            row = struct.unpack_from("<17i", body, 3 + 68 * index)
            rows[row[0]] = row
    return rows


def scenery_rows(client, protos):
    """netId -> (proto id, tile, elevation) of the scenery of those kinds."""
    return {net: (row[1] & 0xFFFFFF, row[2], row[3]) for net, row in audit_rows(client).items()
            if row[1] >> 24 == 2 and row[1] & 0xFFFFFF in protos}


def prove_cartcharge():
    # The Military Base's entrance: a metal pole goes on the mine cart, then dynamite or
    # plastic explosive, then the cart is pushed into the rocks. The server refused the
    # explosive ("Arm the explosive and drop it instead"), which never reaches the cart's script.
    CART, LOADED_POLE, LOADED_CHARGE = 1152, 1153, 1154
    for slot, charge, name in ((1, DYNAMITE, "dynamite (player 2)"), (0, 85, "plastic explosive (the host)")):
        boot("mbclose.map")
        players = two_players()
        carts = scenery_rows(players[0], (CART, LOADED_POLE, LOADED_CHARGE))
        net, (_proto, tile, _elev) = next(iter(carts.items()))
        for pid in (297, charge):
            admin_lines(["giveto %d %d" % (slot, pid)], 0.5)
        admin("place %d %d" % (slot, tile + 1), 1.0)
        players[slot].send("useitemon %d 297" % net, 4.0)
        carts = scenery_rows(players[0], (CART, LOADED_POLE, LOADED_CHARGE))
        net = next((n for n, row in carts.items() if row[0] == LOADED_POLE), net)
        seen = len(players[slot].console())
        players[slot].send("useitemon %d %d" % (net, charge), 4.0)
        carts = scenery_rows(players[0], (CART, LOADED_POLE, LOADED_CHARGE))
        said = [text for text, _a, _c in players[slot].console()[seen:]]
        loaded = [n for n, row in carts.items() if row[0] == LOADED_CHARGE]
        fixed("unarmed %s goes on the mine cart" % name, len(loaded) == 1, "carts %s, said %s" % (carts, said[-2:]))
        players[slot].send("useitemon %d %d" % (loaded[0] if loaded else net, charge), 3.0)
        players[slot].send("invdrop 999999 1", 1.0)
        held = re.findall(r"no dude item netId=999999 ignored \(dude has:(.*)\)", logtext())
        fixed("the %s is used up" % name, bool(held) and not re.search(r"pid=%d\b" % charge, held[-1]),
              held[-1] if held else "")
        if loaded:
            seen = len(players[1 - slot].console())
            players[slot].send("use %d" % loaded[0], 6.0)
            said = [text for text, _a, _c in players[1 - slot].console()[seen:]]
            check("pushing the cart blows the rocks open and pays everyone",
                  any("5000" in text for text in said), repr(said[-4:]))
        shutdown()


    # A door with its own answer to a charge (Vault City's vault, floor 2).
    boot("vctyvlt.map")
    players = two_players()
    for slot in (0, 1):
        admin("elevate %d 1" % slot, 2.0)
    door = next((net for net, row in audit_rows(players[0]).items()
                 if row[1] >> 24 == 2 and row[2] == VAULT_DOOR_TILE and row[3] == 1), 0)
    for slot, charge in ((1, DYNAMITE), (0, 85)):
        admin_lines(["giveto %d %d" % (slot, charge)], 0.5)
        admin("place %d %d" % (slot, VAULT_DOOR_TILE + 1), 1.0)
        seen, floats = len(players[slot].console()), len(players[slot].events(17))
        players[slot].send("useitemon %d %d" % (door, charge), 4.0)
        said = [text for text, _a, _c in players[slot].console()[seen:]]
        remarks = [body[6:].decode("latin1") for body in players[slot].events(17)[floats:]
                   if struct.unpack_from("<i", body, 0)[0] == net_of_slot(slot)]
        fixed("the vault door's script answers player %d's charge %d" % (slot + 1, charge),
              bool(remarks) and not any("does nothing" in t for t in said),
              "over their head %s, said %s" % (remarks[:2], said[:3]))
    shutdown()


def player_row(net):
    return audit_rows(clients[0]).get(net)


def prove_mapharm():
    # A danger a map's own script runs found one player: the script knows one "player". In
    # the Toxic Waste Dump both are irradiated; in the Broken Hills mine the gas on the bottom
    # floor reaches both; Sierra's self-destruct kills by floor, each by their own.
    LARGE_DOSE = "large dose of radiation"
    boot("rndtoxic.map")
    host, second = two_players()
    nets = [net_of_slot(0), net_of_slot(1)]
    admin("timeskip 90", 3.0)
    dosed = [any(LARGE_DOSE in text and addr in (net, 0) for text, addr, _c in who.console())
             for who, net in zip((host, second), nets)]
    fixed("the toxic dump irradiates both players", all(dosed), "host, second: %s" % dosed)
    shutdown()

    boot("broken2.map")
    host, second = two_players()
    nets = [net_of_slot(0), net_of_slot(1)]
    admin("gvar 302 0", 0.5)
    admin("elevate 0 2", 2.0)
    admin("elevate 1 2", 2.0)
    before = [player_row(net)[10] for net in nets]
    admin("timeskip 2", 3.0)
    after = [player_row(net)[10] for net in nets]
    fixed("the mine's gas hurts both players on its floor",
          all(now < then for now, then in zip(after, before)), "hit points %s, then %s" % (before, after))
    shutdown()

    boot("depolva.map")
    host, second = two_players()
    nets = [net_of_slot(0), net_of_slot(1)]
    admin("elevate 0 2", 2.0)
    admin("elevate 1 1", 2.0)
    # Stage 3 of the countdown reaches the second floor down, not the third.
    admin("gvar 150 3", 0.5)
    admin("timeskip 2", 4.0)
    rows = [player_row(net) for net in nets]
    hp = [row[10] for row in rows]
    fixed("the self-destruct kills the player on the floor it has reached, and only them",
          hp[0] > 0 and hp[1] <= 0, "floors %s, hit points %s" % ([row[3] for row in rows], hp))
    admin("gvar 150 4", 0.5)
    admin("elevate 0 0", 2.0)
    admin("revive 1", 2.0)
    admin("elevate 1 0", 2.0)
    admin("timeskip 2", 4.0)
    hp = [player_row(net)[10] for net in nets]
    check("at the last stage it kills both", all(value <= 0 for value in hp), "hit points %s" % hp)
    shutdown()

    # The sabotaged reactor pulses on every third count of its script, which starts over.
    boot("arvillag.map")
    two_players()
    admin("entermap 32", 3.0)
    admin("elevate 0 2", 1.0)
    admin("elevate 1 2", 2.0)
    admin("movdone", 0.3)
    admin("dend", 0.3)
    nets = [net_of_slot(0), net_of_slot(1)]
    before = [player_row(net)[10] for net in nets]
    counted = [admin("gvar 430", 0.5).split()[-1:]]
    admin("gvar 395 1", 40.0)
    after = [player_row(net)[10] for net in nets]
    fixed("the pulse of Gecko's sabotaged reactor hurts both players",
          all(now < then for now, then in zip(after, before)), "hit points %s, then %s (count %s)" % (before, after, counted))
    shutdown()


def prove_boxsave():
    # A game saved while a fighter's gear is in a box forgets whose it is when it is loaded.
    host, second, mark, boxer = sign_up(0, pace="100", bell=False)
    # The gear is off, the bell has not gone: nothing else stands in the way of a save.
    until = time.time() + 40
    while time.time() < until and SPEAR in (pack_pids(second, second.net) or [SPEAR]):
        time.sleep(0.1)
    check("the boxer's gear is off before the bell", not second.events(EVENT_COMBAT_ENTER)
          and SPEAR not in (pack_pids(second, second.net) or [SPEAR]), str(pack_pids(second, second.net)))
    reply = admin("save 3 in-the-ring", 0.2)
    fixed("nothing is saved while the boxer's gear is put away", "save: wrote slot" not in reply, reply[:110])
    fixed("and the refusal says why", "put away" in reply, reply[:110])
    shutdown()


MERK_PID, LENNY_PID, LENNY_GUN, NCR_BAZAAR = 16777361, 16777336, 8, 46


def audit_tiles(client):
    """netId -> the tile everything stands on now, from a fresh state audit."""
    before = len(client.events(60))
    admin("audit", 0.3)
    until = time.time() + 5
    while time.time() < until and not (client.events(60)[before:] and client.events(60)[-1][0] == 1):
        time.sleep(0.2)
    tiles = {}
    for body in client.events(60)[before:]:
        for i in range(struct.unpack_from("<H", body, 1)[0]):
            row = struct.unpack_from("<17i", body, 3 + 68 * i)
            tiles[row[0]] = row[2]
    return tiles


def lenny_start():
    """The second player takes Merk's job: shoot Lenny in his basement. Returns both clients,
    a function giving (what the host carries, what the fighter carries) and Lenny's netId."""
    boot("arvillag.map", extra={"F2_SERVER_PACE_MS": "25"})
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    admin_lines(["stat 1 en 10", "partyxp 0 1000000"], 1.0)  # Lenny hits hard
    admin("timeskip 600", 3.0)
    admin("entermap %d" % NCR_BAZAAR, 8.0)
    admin("gvar 211 1", 0.5)
    admin_lines(["giveto 1 41", "giveto 1 %d" % LENNY_GUN, "giveto 1 9", "giveto 1 18", "giveto 0 41"], 1.0)
    time.sleep(8.0)
    merk, tile = [(n, t) for n, pid, t, _e in snapshot_objects(host) if pid == MERK_PID][-1]
    for offset in (1, -1, 200, -200, 201, -201, 199, -199):
        nodes = len(dialog_nodes(second))
        admin("place 1 %d" % (tile + offset), 0.5)
        second.send("talk %d" % merk, 4.0)
        if len(dialog_nodes(second)) > nodes:
            break
    for text in ("work", "shoot lenny", "probably", ""):
        if len(dialog_nodes(second)) <= nodes:
            break
        nodes = len(dialog_nodes(second))
        options = dialog_nodes(second)[-1][3]
        found = [i for i, o in enumerate(options) if text in o.lower()]
        second.send("dsay %d" % (found[0] if found else 0), 3.0)
    time.sleep(5.0)
    return host, second, lambda: (pack_pids(host, host.net) or [], pack_pids(second, second.net) or [])


def prove_lenny():
    # Merk's fight with Lenny takes the fighter's weapons. The talk that ends it opened by
    # itself, went to the first player, and gave them the weapons.
    host, second, packs = lenny_start()
    check("the second player's pistol is put away for the fight", LENNY_GUN not in packs()[1], str(packs()))
    reply = admin("save 3 mid-fight")
    check("nothing is saved while the things are away", "save: not now" in reply, reply[:100])  # boxsave has the fix
    # Lenny is shot: cdamage hits whoever is nearest to the host, so the host stands next to him,
    # on the side away from the fighter.
    lenny = [n for n, pid, _t, _e in snapshot_objects(host) if pid == LENNY_PID][-1]
    now = audit_tiles(host)
    at, fighter = now[lenny], now[second.net]
    beside = max((at + 1, at - 1, at + 200, at - 200), key=lambda t: hex_distance(t, fighter))
    admin("place 0 %d" % beside, 1.0)
    nodes = (len(dialog_nodes(host)), len(dialog_nodes(second)))
    admin("cdamage 999", 3.0)
    until = time.time() + 40
    talker = None
    while time.time() < until and talker is None:
        order = turn_starts(second)
        if order and order[-1] == second.net:
            second.send("cendturn", 0.3)
        if len(dialog_nodes(second)) > nodes[1]:
            talker = dialog_nodes(second)[-1][1]
        time.sleep(1.0)
    fixed("the closing talk is the fighter's", talker == second.net, "driver %s, fighter %s" % (talker, second.net))
    for _answer in range(6):
        host.send("dsay 0", 1.0)
        second.send("dsay 0", 1.0)
    time.sleep(3.0)
    fixed("and so are the weapons afterwards", LENNY_GUN in packs()[1] and LENNY_GUN not in packs()[0],
          "host %s, fighter %s" % packs())
    reply = admin("save 3 after")
    check("and the game can be saved again", "save: wrote slot 3" in reply, reply[:100])
    shutdown()

    # The fighter dies.
    host, second, packs = lenny_start()
    admin("kill 1", 3.0)
    fixed("a fighter who dies has their weapons with them", LENNY_GUN in packs()[1], str(packs()))
    shutdown()

    # The fighter leaves the game.
    host, second, packs = lenny_start()
    mark = len(logtext())
    second.close()
    time.sleep(4.0)
    fixed("and one who leaves takes them along", "gives the things back" in logtext()[mark:], "")
    shutdown()


EVENT_FLOAT_TEXT = 17
SHEB_SCRIPT = 379  # a New Reno bum who mutters only while he is on screen (ncsheb)


def prove_onscreen():
    # "Is it on screen" asked the server's own camera, which stays where the party came in:
    # scenes far from the entrance never started, and ones near it ran with nobody there.
    boot("arvillag.map")
    host, second = two_players()
    second_net = net_of_slot(1)
    home = [t for n, _p, t, _e in snapshot_objects(host) if n == second_net][-1]
    far = home + 45 * 200

    def bum(tile):
        admin("spawn %d 1 %d %d" % (WEAK_PEASANT, tile, SHEB_SCRIPT), 2.0)
        return int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d " % WEAK_PEASANT, logtext())[-1])

    def floats():
        return len(second.events(EVENT_FLOAT_TEXT))

    near = bum(home + 3)
    admin("place 1 %d" % (home + 5), 1.0)
    second.send("talk %d" % near, 3.0)
    check("a bum beside a player mutters", floats() >= 1, "%d lines" % floats())
    # His own timer is armed now (15 to 35 seconds). Everybody walks away.
    admin("place 0 %d" % far, 0.5)
    admin("place 1 %d" % (far + 4), 1.0)
    before = floats()
    time.sleep(40.0)
    fixed("with everybody far away he says nothing", floats() == before, "%d lines" % (floats() - before))

    other = bum(far + 2)
    before = floats()
    second.send("talk %d" % other, 4.0)
    fixed("one far from the entrance mutters to the player beside him", floats() > before,
          "%d lines" % (floats() - before))
    shutdown()


FAKE_DOG_SCRIPT = 1154
DOG_PARTS, K9_PID = 488, 471


def prove_dogowner():
    # The repaired Navarro dog joins from its own first heartbeat, where nobody is acting, so it
    # went to whoever stood closest to where it appears, however far away its mechanic was.
    boot("arvillag.map")
    host, second = two_players()
    home = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])

    def spawn(script, tile):
        admin("spawn %s 1 %d %d" % (RAIDER, tile, script), 2.0)
        return int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=16777454 ", logtext())[-1])

    host.net, second.net = net_of_slot(0), net_of_slot(1)
    admin("mvar 11 1", 0.5)  # what the doctor's death does: the dog can be repaired
    admin_lines(["place 0 16916", "partyxp 1 100000", "sp 1 500"] + ["skillup 1 13"] * 200, 1.5)
    dog = spawn(FAKE_DOG_SCRIPT, home + 3000)
    admin("place 1 %d" % (home + 3001), 1.0)
    joined = []
    for _try in range(12):
        admin("giveto 1 %d" % DOG_PARTS, 0.5)
        second.send("useitemon %d %d" % (dog, DOG_PARTS), 4.0)
        joined = re.findall(r"pid=%d .*owner=(-?\d+)" % K9_PID, admin("party", 1.0))
        if joined:
            break
    check("the second player repaired the dog and it joined the party", bool(joined), admin("party", 0.5)[-200:])
    fixed("it is the mechanic's dog", bool(joined) and joined[-1] == "1", "owner %s" % joined)
    shutdown()


def prove_askcar():
    # The car takes everybody too: with F2_SERVER_ASK_EXIT=1 the others are asked first,
    # and until the trip is taken the car stays parked where it is.
    boot("arvillag.map", extra={"F2_SERVER_ASK_EXIT": "1"})
    host, second = two_players()

    def car_rows(client):
        return [(net, tile) for net, pid, tile, _e, _f in snapshot_rows(client) if pid == CAR_PID]

    admin("entermap 6", 8.0)  # the Den, where the car is for sale
    if not car_rows(second):
        admin("entermap 5", 8.0)
    admin("gvar 18 1", 0.3)  # the player owns it
    car = car_rows(second)
    check("there is a car on the map", len(car) == 1, "%s" % car)
    if not car:
        shutdown()
        return
    net, tile = car[0]

    def drives():
        return logtext().count("[wmsrv] driver enter")

    def use_car(client, watcher):
        """Returns the question `watcher` got, or None if the party drove off or nothing came."""
        before, asked = drives(), len(watcher.events(EVENT_PROMPT_ASK))
        client.send("use %d" % net, 0.5)
        until = time.time() + 40
        while time.time() < until and len(watcher.events(EVENT_PROMPT_ASK)) == asked and drives() == before:
            time.sleep(0.3)
        time.sleep(2.0)
        fresh = watcher.events(EVENT_PROMPT_ASK)[asked:]
        return struct.unpack_from("<ii", fresh[-1], 0)[1] if fresh else None

    def placed():
        return admin("gvar %d" % GVAR_CAR_PLACED_TILE, 0.2)

    prompt = use_car(second, host)
    fixed("the second player uses the car: the host is asked and nobody has driven off",
          prompt is not None and drives() == 0, "question %s, drives %d" % (prompt, drives()))
    fixed("while the question is up the car is as it was",
          placed().endswith(str(tile)), "car at %d, %s" % (tile, placed()))
    host.send("answer %d 0" % (prompt or 0), 5.0)
    fixed("the host says no: nobody drives and the car is still parked",
          drives() == 0 and "answered NO" in logtext() and placed().endswith(str(tile)), placed())
    time.sleep(4.0)
    prompt = use_car(second, host)
    second.close()
    clients.remove(second)
    time.sleep(5.0)
    fixed("the one who wanted to drive leaves the game: the trip is off",
          prompt is not None and "exit question dropped: the player at the exit is gone" in logtext()
          and drives() == 0 and placed().endswith(str(tile)), placed())
    second = Client("Brother")
    time.sleep(2.5)
    second.send("login Brother", 5.0)
    used = int(re.findall(r"-?\d+", admin("gvar 447", 0.2))[-1]) & 32768
    fixed("and the story does not count the car as used", used == 0, "gvar 447 bit %d" % used)
    admin("save 1", 3.0)
    admin("load 1", 12.0)
    car = car_rows(second)
    fixed("the car is still there after a save and a load", [t for _n, t in car] == [tile], "%s" % car)
    net = car[0][0] if car else net
    time.sleep(4.0)
    driven = drives()
    prompt = use_car(second, host)
    host.send("answer %d 1" % (prompt or 0), 0.5)
    until = time.time() + 15
    while time.time() < until and drives() == driven:
        time.sleep(0.5)
    fixed("the host says yes: the party drives off in the car",
          prompt is not None and drives() == driven + 1 and "inCar=1" in logtext().split("[wmsrv] driver enter")[-1][:200],
          "question %s, drives %d" % (prompt, drives() - driven))
    shutdown()
EVENT_ACCOUNT_STATE = 70


def prove_joinwait():
    # Two players trading: a third waits, their trade stands, and leaving it lets them in.
    boot("arvillag.map")
    host, second = two_players()
    for ending in ("bdone", "leave"):
        host.send("talk %d" % net_of_slot(1), 5.0)
        prompt = re.findall(r"trade INVITE prompt (\d+)", logtext())
        mark = len(logtext())
        second.send("answer %s 1" % (prompt[-1] if prompt else 0), 2.0)
        check("the trade is open", "trade OPEN" in logtext()[mark:])
        name = "Third" if ending == "bdone" else "Fourth"
        mark = len(logtext())
        third = Client(name)
        time.sleep(2.0)
        third.send("login " + name, 3.0)
        said = logtext()[mark:]
        fixed("a new name during a trade does not cancel or join it",
              "closed: reason" not in said and "SPAWNED" not in said)
        fixed("its game is told that two players are trading",
              struct.pack("<ii", 0, 3) in third.events(EVENT_ACCOUNT_STATE))
        fixed("the others are told who waits for the trade",
              (name + " is waiting and will join when the trade is over.") in [t for t, _n, _c in host.console()])
        if ending == "bdone":
            host.send("bdone", 4.0)
        else:
            second.close()
            time.sleep(4.0)
        check("the trade ended (%s) and the new player was placed" % ending,
              "account '%s' -> slot" % name in logtext()[mark:])
    shutdown()

    boot("arvillag.map")
    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    host.send("cstart", 3.0)
    newbie = Client("Newbie")
    time.sleep(2.0)
    newbie.send("login Newbie", 3.0)
    line = "Newbie is waiting and will join when the fight is over."
    fixed("a new name during a fight: the others are told who waits and for what",
          line in [text for text, _net, _channel in host.console()])
    mark = len(logtext())
    host.send("cendcombat", 6.0)
    host.send("cendturn", 4.0)
    check("the fight ended and the new player was placed", "SPAWNED" in logtext()[mark:])
    for name in ["Three", "Four", "Five", "Six", "Seven", "Eight"]:
        other = Client(name)
        time.sleep(1.0)
        other.send("login " + name, 2.0)
    check("eight names have a character", "registry now 8" in logtext())
    ninth = Client("Ninth")
    time.sleep(2.0)
    mark = len(logtext())
    ninth.send("login Ninth", 5.0)
    session = bytes(ninth.buf[6:10])
    fixed("the ninth name is told that no character is free",
          session + struct.pack("<i", 2) in ninth.events(EVENT_ACCOUNT_STATE))
    said = logtext()[mark:]
    check("the server log says why", "denied (registry full" in said)
    fixed("and is then closed like the other refusals", "client dropped (kicked)" in said)

MORDINO_NET = 674  # Big Jesus Mordino on New Reno's first map
SULIK_PID = 97


def prove_slavesale():
    # The slave buyers list the party's companions, whoever they follow: player 2 sold player
    # 1's Sulik and kept the money. Their own companion they may still sell.
    def sell(owner):
        boot("newr1.map")
        _host, second = two_players()
        admin("elevate 0 2", 1.5)
        admin("elevate 1 2", 1.5)
        admin("place 1 12081", 0.5)
        admin("place 0 12682", 0.5)
        admin("gvar 357 3", 0.5)  # Mordino's friend
        admin("gvar 11 1", 0.5)  # a slaver
        admin("spawn 0x%08X 1 near" % (0x01000000 | SULIK_PID), 1.0)
        admin("partyadd %d %d" % (SULIK_PID, owner), 3.0)
        if not dialog_nodes(second):
            second.send("talk %d" % MORDINO_NET, 7.0)
        said = []
        for text in ("Are you Jesus", "sell slaves", "right here", "fair price"):
            nodes = dialog_nodes(second)
            hit = [i for i, option in enumerate(nodes[-1][3]) if text.lower() in option.lower()] if nodes else []
            if not hit:
                break
            said.append(text)
            second.send("dsay %d" % hit[0], 2.5)
        party = admin("party", 0.5)
        shutdown()
        return said, "pid=%d " % SULIK_PID in party

    said, there = sell(0)
    check("player 2 asks Mordino to buy slaves", said[:1] == ["Are you Jesus"], "said %s" % said)
    fixed("player 1's companion is not theirs to sell", there, "said %s, Sulik in the party: %s" % (said, there))
    said, there = sell(1)
    check("their own companion is", not there, "said %s, Sulik in the party: %s" % (said, there))


FLARE, LIT_FLARE, PERK_GHOST, SKILL_SNEAK = 79, 205, 38, 8


def sneak_values():
    """Each player's own Sneak, as the server has it now: with no points left to spend, a
    skillup changes nothing and answers with the value."""
    values = [re.findall(r"\(value (-?\d+),", admin("skillup %d %d" % (slot, SKILL_SNEAK), 0.3)) for slot in (0, 1)]
    return [int(v[0]) for v in values if v]


def prove_ghostlight():
    # Ghost's sneak bonus and the to-hit penalty for darkness go by the light where the one in
    # question stands, not by the first player's spot or by the target's own glow.
    boot("arvillag.map")
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    far = at + 2400
    admin("timeskip 960", 3.0)  # 8:21 in the morning, so this is past midnight
    admin_lines(["stat %d %s" % (slot, what) for slot in (0, 1) for what in ("st 6", "pe 5", "en 10", "in 1")]
                + ["stat 0 ag 9", "stat 1 ag 1", "partyxp 0 400000", "sp 0 99", "sp 1 99",
                   "give %d 1" % FLARE, "give %d 30" % SPEAR,
                   "place 0 %d" % at, "place 1 %d" % far], 2.0)
    night = floor_levels(host)[0]
    # Ghost wants Sneak 60. Spent by the players themselves, so nothing is left to refund.
    for client in (host, second):
        client.send("sheetopen", 0.5)
        for _ in range(80):
            client.send("skillup %d" % SKILL_SNEAK, 0.02)
        client.send("sheetclose", 0.8)
    admin_lines(["place 0 %d" % at, "place 1 %d" % far], 1.0)
    admin_lines(["perkpick %d %d" % (slot, PERK_GHOST) for slot in (0, 1)] + ["sp 0 0", "sp 1 0"], 1.0)
    dark = sneak_values()
    # Ghost's bonus is 20: what each has beyond the Sneak without it.
    base = [v - 20 for v in dark]
    night = floor_levels(host)[0]
    check("it is night, and both have Ghost", night <= 26214 and len(dark) == 2,
          "light %d, sneak %s" % (night, dark))
    # A flare lit and dropped, with nobody near it yet.
    admin_lines(["place 0 %d" % at, "place 1 %d" % far], 1.0)
    host.send("useitem %d" % FLARE, 1.0)
    host.send("invdrop %s 1" % pack_net(host, LIT_FLARE), 1.0)
    for slot, name in ((0, "first"), (1, "second")):
        other = 1 - slot
        admin_lines(["place %d %d" % (slot, at + 1), "place %d %d" % (other, far)], 1.5)
        got = [v - b for v, b in zip(sneak_values(), base)]
        fixed("only the %s player, beside the lit flare, loses the bonus" % name,
              got[slot] == 0 and got[other] == 20, "bonus %s" % got)

    # Throws at the second player from five hexes: with these stats darkness leaves no chance.
    # The lit flare still lies at `at`.
    def throws(target, count):
        admin_lines(["place 0 %d" % (target - 5), "place 1 %d" % target], 1.0)
        mark = len(host.console())
        until = time.time() + 40
        while time.time() < until:
            said = [line[0] for line in host.console()[mark:]]
            hits = len([line for line in said if re.search("Brother (was|is)", line)])
            misses = len([line for line in said if "You missed" in line])
            if hits or misses >= count:
                break
            # Whoever's turn it is; a verb that comes too early is refused, so it is sent again.
            order = turn_starts(host)
            if len(host.events(EVENT_COMBAT_EXIT)) >= len(host.events(EVENT_COMBAT_ENTER)):
                host.send("cstart", 1.0)  # no hard feelings yet, so the fight ended
            elif order and order[-1] == host.net:
                host.send("cattack %d 3" % second.net, 1.5)  # the spear's throw
                host.send("cendturn", 0.5)
            elif order and order[-1] == second.net:
                second.send("cendturn", 0.5)
            time.sleep(0.1)
        return hits, misses

    spear = pack_net(host, SPEAR)
    host.send("invwield %s 1" % spear, 1.0)
    admin_lines(["place 0 %d" % (far - 5), "place 1 %d" % far], 1.0)
    hits, misses = throws(far, 8)
    fixed("in the dark the second player's own glow does not count: every throw misses",
          hits == 0 and misses >= 8, "%d hits, %d misses" % (hits, misses))
    hits, misses = throws(at + 1, 25)
    check("beside the flare the same throws do hit", hits > 0, "%d hits, %d misses" % (hits, misses))
    shutdown()


def et_tu_gvar(number, value=None):
    out = admin("gvar %d%s" % (number, "" if value is None else " %d" % value), 0.2)
    return int(re.findall(r"= (-?\d+)", out)[-1])


def said_within(text, mark, seconds, *clients_):
    """Wait for a line in the log, ending films and death screens as the players would."""
    until = time.time() + seconds
    while time.time() < until and text not in logtext()[mark:]:
        for client in clients_:
            client.send("movdone", 0.2)
        time.sleep(1.0)
    return text in logtext()[mark:]


def prove_lostgame():
    # Fallout Et Tu ends the game when the party loses: the Vault's water runs out, or they are
    # still inside the Military Base when it blows up. The server dropped that, and everybody
    # played on. Needs a game folder with Fallout Et Tu in it.
    WATER_DAYS, BOIL, VATS_BLOWN, KILL_VATS, COUNTDOWN, FILM_DONE = 1010, 5000, 1017, 1308, 1147, 1180
    EVENT_MOVIE_PLAY = 42

    def alive():
        return [(player_row(net) or [0] * 11)[10] > 0 for net in (net_of_slot(0), net_of_slot(1))]

    def water_runs_out():
        et_tu_gvar(WATER_DAYS, 1)
        et_tu_gvar(BOIL, 2)
        admin("timeskip 2880", 1.0)
        admin("entermap 0", 2.0)

    boot("shadyw.map")
    host, second = two_players()
    now = int(re.findall(r"gametime=(\d+)", admin("timeskip 1", 0.6))[-1]) // 10
    et_tu_gvar(VATS_BLOWN, 1)
    et_tu_gvar(KILL_VATS, 2)
    et_tu_gvar(COUNTDOWN, now + 40)
    admin("entermap 32", 6.0)
    admin("save 1 counting-down", 2.0)
    mark = len(logtext())
    films = len(second.events(EVENT_MOVIE_PLAY))
    died = said_within(EVENT_PARTY_WIPE_LINE, mark, 75, host, second)
    fixed("when the Military Base blows up around them the party dies", died, "film done=%d" % et_tu_gvar(FILM_DONE))
    if not expect_defect:
        check("after the film was shown", len(second.events(EVENT_MOVIE_PLAY)) > films)
        for client in (host, second):
            client.send("wipeack", 0.2)
        check("and the last save is loaded", said_within("party wipe -> reload slot", mark, 60, host, second))
        mark = len(logtext())
        check("the same save does not kill them a second time",
              said_within("the party is spared", mark, 75, host, second)
              and EVENT_PARTY_WIPE_LINE not in logtext()[mark:])
        time.sleep(3.0)
        check("both are alive", all(alive()), str(alive()))

    admin("save 2 newer", 2.0)
    mark = len(logtext())
    water_runs_out()
    died = said_within(EVENT_PARTY_WIPE_LINE, mark, 45, host, second)
    fixed("on the travel map the water running out kills the party", died)
    if not expect_defect:
        for client in (host, second):
            client.send("wipeack", 0.2)
        check("and the newer save is loaded", said_within("party wipe -> reload slot 2", mark, 60, host, second))
        time.sleep(4.0)
        check("both are alive again", all(alive()), str(alive()))
    shutdown()

    if not expect_defect:
        boot("shadyw.map")
        host, second = two_players()
        mark = len(logtext())
        water_runs_out()
        died = said_within(EVENT_PARTY_WIPE_LINE, mark, 45, host, second)
        for client in (host, second):
            client.send("wipeack", 0.2)
        check("with no save at all the party gets back up",
              died and said_within("gets back up", mark, 60, host, second))
        mark = len(logtext())
        time.sleep(8.0)
        check("and does not die again", EVENT_PARTY_WIPE_LINE not in logtext()[mark:] and all(alive()))
        shutdown()


def prove_invasion():
    # Fallout Et Tu's towns are overrun when their day has passed, which its global script
    # looks at on the travel map. The server never ran it there.
    HUB_DAYS, SHADY_DAYS, V13_DAYS, V13_TAKEN, SHADY_TAKEN, HUB_TAKEN = 1150, 1153, 1154, 1011, 1012, 1014
    boot("shadyw.map")
    host, second = two_players()
    check("the time limit the settings leave off is off", et_tu_gvar(V13_DAYS) == 999999)
    et_tu_gvar(HUB_DAYS, 1)
    et_tu_gvar(SHADY_DAYS, 1)
    admin("timeskip 4320", 2.0)
    check("no town is overrun while the party stays in one", et_tu_gvar(SHADY_TAKEN) == 0 and et_tu_gvar(HUB_TAKEN) == 0)
    mark = len(logtext())
    admin("entermap 0", 8.0)
    towns = (et_tu_gvar(SHADY_TAKEN), et_tu_gvar(HUB_TAKEN))
    fixed("on the travel map Shady Sands and the Hub fall", towns == (1, 1), str(towns))
    check("Vault 13, with its limit off, does not", et_tu_gvar(V13_TAKEN) == 0)
    check("nobody died of it", EVENT_PARTY_WIPE_LINE not in logtext()[mark:])
    errors = [line for line in logtext()[mark:].splitlines() if "Error" in line]
    check("the scripts ran without an error", not errors, " / ".join(errors[:3])[:200])
    shutdown()


def prove_ettuitems():
    # Fallout Et Tu's people look for a quest item in the party and take it from whoever has
    # it. Only the first player and the companions were in that party, so an item a second
    # player carried was not there. Neal in the Junktown bar and his urn. Needs a game folder
    # with Fallout Et Tu in it.
    URN, GVAR_URN_STOLEN, JUNKTOWN_BAR = 112, 1286, 11

    def carries(client, net):
        return URN in (pack_pids(client, net) or [])

    for talker, label in ((1, "the player who carries it talks"), (0, "a teammate talks")):
        boot("shadyw.map")
        players = two_players()
        host, second = players
        second_net = net_of_slot(1)
        admin("entermap %d" % JUNKTOWN_BAR, 5.0)
        # Neal talks in the evening; in the small hours he throws the party out.
        hour = int(re.findall(r"gametime=(\d+)", admin("timeskip 1", 0.6))[-1]) // 36000 % 24
        admin("timeskip %d" % ((20 - hour) % 24 * 60 or 1), 3.0)
        neal = None
        for net, pid, tile, elevation in snapshot_objects(second)[::-1]:
            if pid >> 24 != 1 or net in (net_of_slot(0), second_net):
                continue
            seen = len(second.console())
            second.send("look %d" % net, 0.2)
            if any("overworked" in line[0] for line in second.console()[seen:]):
                neal = (net, tile)
                break
        check("Neal is in his bar", neal is not None)
        if neal is None:
            shutdown()
            return
        admin("giveto 1 %d" % URN, 1.0)
        # The other one stays at the door.
        admin("place %d %d" % (talker, neal[1] + 2), 1.0)
        nodes = len(dialog_nodes(players[talker]))
        players[talker].send("talk %d" % neal[0], 6.0)
        said = dialog_nodes(players[talker])[nodes:]
        options = said[-1][3] if said else []
        offered = [i for i, text in enumerate(options) if "urn back" in text]
        fixed("%s: Neal is offered his urn" % label, bool(offered), str(options)[:200])
        if offered:
            players[talker].send("dsay %d" % offered[0], 4.0)
            players[talker].send("dsay 0", 3.0)
        stolen = admin("gvar %d" % GVAR_URN_STOLEN, 0.3)
        fixed("%s: Neal has it back" % label, stolen.endswith("= 2"), stolen)
        fixed("%s: it left the pack it was in" % label, not carries(second, second_net),
              str(pack_pids(second, second_net)))
        shutdown()


def prove_hostaway():
    """The first player's body cannot be parked. While that player is gone and another
    is connected, creatures leave it alone and nothing takes its hit points."""
    boot("arcaves.map")  # no villagers to take offence
    host, second = two_players()
    host.net, second.net = net_of_slot(0), net_of_slot(1)
    at = int(re.findall(r"\[actors\] srv slot=0 obj=\S+ netId=\d+ pid=\S+ tile=(-?\d+)", logtext())[-1])
    admin_lines(["stat 1 st 10", "stat 1 ag 10", "stat 1 lk 10", "partyxp 0 60000", "place 0 %d" % at, "place 1 %d" % (at + 2)], 1.0)

    def hurt():
        """What the other player has been told about the first player's body."""
        return [(k, f[k]) for net, f in map(delta_fields, second.events(EVENT_OBJECT_DELTA)[seen:])
                if net == host_net for k in ("hp", "results") if k in f]

    def against_host():
        return [line[0] for line in second.console()
                if "Tester was" in line[0] or "attacks Tester" in line[0]]

    def raider(pid=WEAK_PEASANT):  # few hit points: it dies before it can run off
        mark = len(logtext())
        admin("spawn %d 1 %d" % (pid, at + 1), 1.0)
        return int(re.findall(r"\[evt\] SPAWN\s+net=(\d+) pid=%d" % pid, logtext()[mark:])[-1])

    host_net = host.net
    host.close()
    time.sleep(3.0)
    seen = len(second.events(EVENT_OBJECT_DELTA))
    enemy = raider()
    exits = len(second.events(EVENT_COMBAT_EXIT))
    admin("aggro 1", 4.0)
    if len(second.events(EVENT_COMBAT_EXIT)) > exits or not turn_starts(second):
        second.send("cstart", 3.0)
    # One blow at the absent body itself, standing for a blast or a stray burst.
    wait_for_turn_of(second, 1, {1: second})
    admin("crithit 1", 0.2)
    second.send("cattack %d -1 6" % host_net, 3.0)

    def dead():
        return any(f.get("results", 0) & DAM_DEAD for net, f in
                   map(delta_fields, second.events(EVENT_OBJECT_DELTA)) if net == enemy)

    until = time.time() + 45
    while time.time() < until and not (dead() and len(second.events(EVENT_COMBAT_EXIT)) > exits):
        admin("crithit 1", 0.1)
        second.send("cattack %d -1 6" % enemy, 1.0)  # at the eyes: it is over sooner
        second.send("cendturn", 1.0)
    fixed("nobody attacks the absent first player, and nothing hurts them",
          not [line for line in against_host() if "attacks" in line], str(against_host()[-3:]))
    fixed("the other player wins the fight and it ends",
          dead() and len(second.events(EVENT_COMBAT_EXIT)) > exits)
    fixed("the absent player's hit points are unchanged", not hurt(), str(hurt()))

    host = Client("Tester")
    time.sleep(2.5)
    host.send("login Tester", 3.0)
    enemy = raider()
    admin("aggro 1", 3.0)
    until = time.time() + 30
    attacked = lambda: any("attacks you" in line[0] or "You were" in line[0] for line in host.console())
    while time.time() < until and not attacked():
        second.send("cendturn", 0.5)
        host.send("cendturn", 1.0)
    check("back in the game they are attacked like anybody", attacked(),
          str([line[0] for line in host.console()][-4:]))


modes = {"slavesale": prove_slavesale, "floorlight": prove_floorlight, "chestclose": prove_chestclose, "skinning": prove_skinning,
         "templechest": prove_templechest, "laddie": prove_laddie, "gangwar": prove_gangwar,
         "scenelock": prove_scenelock, "reviewpick": prove_reviewpick, "brahminnight": prove_brahminnight,
         "twofloors": prove_twofloors, "stealalone": prove_stealalone, "stealends": prove_stealends,
         "stealcaught": prove_stealcaught, "boxring": prove_boxring, "boxear": prove_boxear,
         "boxdeath": prove_boxdeath,
         "timer": prove_timer, "templexp": prove_templexp, "rest": prove_rest, "deadrest": prove_deadrest, "pariah": prove_pariah,
         "cancel": prove_cancel, "create": prove_create, "reach": prove_reach, "retry": prove_retry,
         "lvlsfx": prove_lvlsfx, "ownline": prove_ownline, "joinfreeze": prove_joinfreeze,
         "entryring": prove_entryring, "sneakrun": prove_sneakrun, "hostplace": prove_hostplace, "placewalk": prove_placewalk, "companions": prove_companions, "dogs": prove_dogs, "rocks": prove_rocks, "armoroff": prove_armoroff,
         "bess": prove_bess, "bunload": prove_bunload, "gestures": prove_gestures, "pronekill": prove_pronekill, "orders": prove_orders,
         "trap": prove_trap, "orderspages": prove_orderspages, "healcap": prove_healcap,
         "deadentry": prove_deadentry, "vaultsuit": prove_vaultsuit, "horrigan": prove_horrigan,
         "cartracks": prove_cartracks, "rotkeys": prove_rotkeys, "drugtravel": prove_drugtravel, "drugdeath": prove_drugdeath,
         "renocar": prove_renocar, "caveladder": prove_caveladder, "cavestuck": prove_cavestuck, "askexit": prove_askexit,
         "exitplain": prove_exitplain, "renotheft": prove_renotheft,
         "modscripts": prove_modscripts, "teamhit": prove_teamhit, "charge": prove_charge,
         "boxdrop": prove_boxdrop, "boxaway": prove_boxaway,
         "moddrink": prove_moddrink,
         "lockedbox": prove_lockedbox, "wornput": prove_wornput, "lootgear": prove_lootgear, "tradekeep": prove_tradekeep,
         "talkdriver": prove_talkdriver, "gruthar": prove_gruthar, "wedding": prove_wedding,
         "kills": prove_kills,
         "townexit": prove_townexit, "rideparty": prove_rideparty, "travelperk": prove_travelperk, "askladder": prove_askladder, "rigblows": prove_rigblows, "duel": prove_duel,
         "powercut": prove_powercut, "staleback": prove_staleback, "talkchat": prove_talkchat, "itemscript": prove_itemscript, "quitwait": prove_quitwait, "abandoned": prove_abandoned, "dupkick": prove_dupkick, "wipesave": prove_wipesave, "failsave": prove_failsave, "pendinglogin": prove_pendinglogin, "claimowned": prove_claimowned, "flood": prove_flood, "perkdrop": prove_perkdrop, "wmclamp": prove_wmclamp, "cmdlocal": prove_cmdlocal,
         "geck": prove_geck, "modself": prove_modself,
         "useline": prove_useline, "restparty": prove_restparty, "restbusy": prove_restbusy,
         "cartcharge": prove_cartcharge, "mapharm": prove_mapharm,
         "onscreen": prove_onscreen, "dogowner": prove_dogowner, "lenny": prove_lenny, "boxsave": prove_boxsave,
         "askcar": prove_askcar,
         "joinwait": prove_joinwait,
         "ghostlight": prove_ghostlight,
         "ettuitems": prove_ettuitems, "lostgame": prove_lostgame, "invasion": prove_invasion,
         "hostaway": prove_hostaway, "oldjourney": prove_oldjourney}
try:
    for name in ([m for m in modes if not m.startswith("mod") and m not in ("lostgame", "invasion", "ettuitems")]
                 if what == "all" else [what]):
        if name not in modes:
            raise SystemExit("unknown proof '%s'" % name)
        print("== " + name)
        modes[name]()
finally:
    if srv is not None:
        shutdown()

failed = [name for name, ok, _detail in results if not ok]
print("")
print("%d/%d checks passed%s" % (len(results) - len(failed), len(results),
                                  " (the defects were reproduced as expected)" if expect_defect and not failed else ""))
for name in failed:
    print("   FAILED: " + name)
sys.exit(1 if failed else 0)