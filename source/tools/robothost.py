"""Test: a stand-in for the HOST's game, for the joining side of the real game.

The other half of tools\\robotfriend.py: this program does what a hosting game does to be reached (src\\game\\net.cpp,
src\\game\\meet.cpp) and nothing of the game itself. It asks the address servers how its socket looks from outside,
leaves that address at the meeting point under an invite code, asks the meeting point who calls, rings the caller it
is told of ten times a second, answers every knock with a ring to where the knock came from, and once controller
packets come it says four times a second that a level is in play (no pictures, no sound: the joining game then says
"no picture yet" and stays connected). It prints no address.

The invite code is made elsewhere first (the test's runner asks the meeting point for one with a made-up address and
a secret) and taken over here with that secret, so that the joining game can be given the code before this program
has started somewhere else on the internet.

    python robothost.py --code WOLF-4271 --secret <hex> --seconds 60 --out report.txt

  --wait N      how long it waits for a caller (150)
  --seconds N   how long it stays once a caller is in (40)
  --every N     how often the meeting point is asked who calls, in seconds (2, as a game whose code is new)
  --move N      so long after the caller is in, this side's port is given up and everything goes from a new one, as
                after its router gave it another outside port: what it sends reaches the caller's router from a
                place that router has never sent to, and the meeting point is told the new address
  --tell-late S ... and is told it S seconds late (the caller asks before the new address is there)
  --meet, --stun, --port as robotfriend.py

Exit code 0: a caller's knocks and controller packets arrived.
"""
import argparse
import json
import random
import select
import socket
import struct
import sys
import time
import urllib.request

MARK = b"S2T1"
PROTOCOL = 3
PAD, BYE, STATE, ECHO, KNOCK, RING = 1, 5, 8, 9, 15, 16


def key_of(code):
    # (as src\game\net.cpp makes the key of an invite code; the starting number is the game's own)
    h = 1469598103934665603
    for c in ("S2 invite " + code).encode():
        h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h or 1


def ms_now():
    return int(time.monotonic() * 1000) & 0xFFFFFFFF


def stun(sock, servers, tries=3):
    answers = [None] * len(servers)
    ids = [bytes(random.getrandbits(8) for _ in range(12)) for _ in servers]
    for _ in range(tries):
        for i, s in enumerate(servers):
            if s and answers[i] is None:
                try:
                    sock.sendto(b"\x00\x01\x00\x00\x21\x12\xa4\x42" + ids[i], s)
                except OSError:
                    pass
        end = time.monotonic() + 1.0
        while time.monotonic() < end and any(a is None and s for a, s in zip(answers, servers)):
            r, _, _ = select.select([sock], [], [], max(0.0, end - time.monotonic()))
            if not r:
                break
            try:
                data, _ = sock.recvfrom(2048)
            except OSError:
                continue
            if len(data) < 20 or data[0:2] != b"\x01\x01":
                continue
            for i in range(len(servers)):
                if data[8:20] != ids[i]:
                    continue
                at = 20
                while at + 4 <= len(data):
                    kind, size = struct.unpack("!HH", data[at:at + 4])
                    if kind == 0x0020 and size >= 8:
                        port = struct.unpack("!H", data[at + 6:at + 8])[0] ^ 0x2112
                        ip = bytes(a ^ b for a, b in zip(data[at + 8:at + 12], b"\x21\x12\xa4\x42"))
                        answers[i] = (socket.inet_ntoa(ip), port)
                    at += 4 + size + (-size % 4)
        if all(a is not None or not s for a, s in zip(answers, servers)):
            break
    return answers


def post(url, body, timeout=6.0):
    req = urllib.request.Request(url, data=json.dumps(body).encode(), headers={"content-type": "application/json", "user-agent": "S2-coop"}, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, json.loads(r.read().decode() or "{}")
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read().decode() or "{}")
        except Exception:
            return e.code, {}
    except Exception:
        return 0, {}


def resolve(text):
    host, _, port = text.strip().rpartition(":")
    try:
        return (socket.gethostbyname(host), int(port))
    except OSError:
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--code", required=True)
    ap.add_argument("--secret", required=True)
    ap.add_argument("--meet", default="https://s2-meet.meeting-point.workers.dev")
    ap.add_argument("--stun", default="stun.l.google.com:19302,stun.cloudflare.com:3478,stun1.l.google.com:19302")
    ap.add_argument("--bind", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--wait", type=float, default=150)
    ap.add_argument("--seconds", type=float, default=40)
    ap.add_argument("--every", type=float, default=2.0)
    ap.add_argument("--move", type=float, default=0)
    ap.add_argument("--tell-late", type=float, default=0)
    ap.add_argument("--name", default="ROBOTHOST")
    ap.add_argument("--out", default="")
    args, _ = ap.parse_known_args()
    t0 = time.monotonic()
    lines = []
    report = {"connected": False}

    def say(text):
        line = "%8.2f  %s" % (time.monotonic() - t0, text)
        lines.append(line)
        print(line, flush=True)

    def done(code):
        if args.out:
            with open(args.out, "w", encoding="utf-8") as f:
                f.write("\n".join(lines) + "\n" + json.dumps(report, indent=1) + "\n")
        return code

    code = args.code.strip().upper()
    key = key_of(code)
    instance = random.getrandbits(32) or 1
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((args.bind, args.port))
    sock.setblocking(False)
    servers = [resolve(s) for s in args.stun.split(",") if s.strip()]
    got = [a for a in stun(sock, servers) if a]
    if not got:
        say("the address servers do not answer")
        return done(3)
    mine = got[0]
    report["own_side"] = "one outside port for every destination" if len(set(got)) == 1 else "another outside port for each destination"
    say("this side from outside: %s" % report["own_side"])
    meet = args.meet.rstrip("/")
    status, answer = post(meet + "/host", {"addr": "%s:%d" % mine, "secret": args.secret, "code": code})
    if status != 200 or answer.get("code") != code:
        say("the meeting point did not hand the code over (%d)" % status)
        return done(3)
    say("the code is this side's now; waiting for a caller")

    def ring(to, flags, session):
        pkt = bytearray(48)
        pkt[0:4] = MARK
        pkt[4], pkt[5], pkt[6] = RING, PROTOCOL, flags
        struct.pack_into("<QII", pkt, 8, key, session, instance)
        name = args.name.encode("latin-1")[:20]
        pkt[24:24 + len(name)] = name
        try:
            sock.sendto(pkt, to)
        except OSError:
            pass

    caller = None          # the address the meeting point named
    named_at = None
    named_first = None
    asked = kept = 0.0
    rang = 0.0
    counts = dict(rings=0, knocks=0, openers=0, pads=0, knocks_elsewhere=0, moved=0, named_again=0)
    was_quiet = False
    last_other = None
    moved_done = False
    moved_at = tell_at = None
    first_knock = first_pad = None
    client = None          # where the caller's knocks and controller packets come from
    session = 0
    stated = 0.0
    last_pad = None
    start = time.monotonic()
    while True:
        now = time.monotonic()
        if first_pad is None and now - start > args.wait:
            break
        if first_pad is not None and (now - first_pad > args.seconds or (last_pad is not None and now - last_pad > 12)):
            break
        # (as a hosting game: who calls is asked while nobody is in, and again, every second, while the one who is in
        # is not heard: his address may be what changed)
        quiet = first_pad is not None and last_pad is not None and now - last_pad > 1.0
        if quiet and not was_quiet:
            say("nothing has come from the caller for a second: the meeting point is asked who calls")
        was_quiet = quiet
        if (first_pad is None or quiet) and now - asked >= (1.0 if caller or quiet else args.every):
            asked = now
            status, answer = post(meet + "/wait", {"code": code, "secret": args.secret})
            j = answer.get("joiner") if status == 200 else None
            if j and not j.startswith("0.0.0.0"):
                ip, _, port = j.rpartition(":")
                new = (ip, int(port))
                if new != caller:
                    caller, named_at = new, now
                    named_first = named_first if named_first is not None else now
                    say("the meeting point names a caller: it is rung" if first_pad is None else "the meeting point names ANOTHER place for the caller: it is rung there")
                    if first_pad is not None:
                        counts["named_again"] += 1
            elif j and caller:
                say("the caller took its address back")
                caller = None
        if args.move and not moved_done and first_pad is not None and now - first_pad >= args.move:
            moved_done = True
            moved_at = now
            say("this side's port is given up, as after its router gave it another outside port: everything goes from a new one from now on")
            try:
                sock.close()
            except OSError:
                pass
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.bind((args.bind, 0))
            sock.setblocking(False)
            got2 = [a for a in stun(sock, servers, 2) if a]
            if got2:
                mine = got2[0]
            tell_at = time.monotonic() + args.tell_late
            now = time.monotonic()
        if tell_at is not None and now >= tell_at:
            tell_at = None
            status, answer = post(meet + "/host", {"addr": "%s:%d" % mine, "secret": args.secret, "code": code})
            say("the meeting point has this side's new address (%d), %.2f s after the port was given up" % (status, time.monotonic() - moved_at))
            now = time.monotonic()
        if now - kept > 10:      # (the outside port stays open and known)
            kept = now
            try:
                sock.sendto(b"\x00\x01\x00\x00\x21\x12\xa4\x42" + bytes(12), servers[0])
            except (OSError, TypeError):
                pass
        if caller and (first_pad is None or quiet) and now - rang >= 0.1 and now - named_at < 30:
            rang = now
            ring(caller, 4, 0)
            counts["rings"] += 1
        if client and now - stated >= 0.25:
            stated = now
            pkt = bytearray(24)
            pkt[0:4] = MARK
            pkt[4], pkt[5], pkt[6] = STATE, PROTOCOL, 1
            pkt[9], pkt[10] = 100, 100
            struct.pack_into("<HBB", pkt, 12, 720, 60, 1)
            struct.pack_into("<II", pkt, 16, ms_now(), session)
            try:
                sock.sendto(pkt, client)
            except OSError:
                pass
        r, _, _ = select.select([sock], [], [], 0.01)
        while r:
            try:
                data, src = sock.recvfrom(2048)
            except OSError:
                break
            if len(data) < 5 or data[0:4] != MARK:
                continue
            if data[4] == KNOCK and len(data) >= 24:
                k, s, inst = struct.unpack_from("<QII", data, 8)
                if k != key or inst == instance:
                    continue
                if data[7]:
                    counts["openers"] += 1
                    if counts["openers"] == 1:
                        say("an OPENING packet of the caller arrived (a life of %d hops): it lived longer than it should" % data[7])
                counts["knocks"] += 1
                if caller and src != caller:
                    counts["knocks_elsewhere"] += 1
                if first_knock is None:
                    first_knock = now
                    say("the caller's first knock arrives %.2f s after it was named%s" % (now - (named_at or now), "" if not caller or src == caller else ", from ANOTHER place than the one named"))
                ring(src, 1 | 4, s)
            elif data[4] == PAD and len(data) >= 72:
                seq = struct.unpack_from("<I", data, 6)[0]
                s = struct.unpack_from("<I", data, 48)[0]
                counts["pads"] += 1
                last_pad = now
                if first_pad is None:
                    first_pad = now
                    client, session = src, s
                    report["connected"] = True
                    say("the caller's controller packets arrive: it is in, %.2f s after it was named" % (now - (named_at or now)))
                elif s == session and src != client:
                    # (the same joining from another place: its game called again from a new port)
                    silent = now - last_other if last_other else 0.0
                    client = src
                    counts["moved"] += 1
                    say("the caller's controller packets come from ANOTHER place now (%s the one the meeting point named last), %.2f s after the last packet from the place before" % (
                        "it is" if src == caller else "NOT", silent))
                    report["moved"] = counts["moved"]
                    report["moved_after_silence_s"] = round(silent, 2)
                    if moved_at is not None and "back_after_own_move_s" not in report:
                        report["back_after_own_move_s"] = round(now - moved_at, 2)
                        say("the caller is back %.2f s after this side's port was given up" % (now - moved_at))
                last_other = now
                if seq % 16 == 0:
                    echo = bytearray(17)
                    echo[0:4] = MARK
                    echo[4] = ECHO
                    struct.pack_into("<III", echo, 5, seq, struct.unpack_from("<I", data, 44)[0], ms_now())
                    try:
                        sock.sendto(echo, src)
                    except OSError:
                        pass
            elif data[4] == BYE:
                say("the caller says goodbye")
                last_pad = now - 100
            r, _, _ = select.select([sock], [], [], 0)
    report.update(rings_sent=counts["rings"], knocks=counts["knocks"], opening_packets_that_arrived=counts["openers"], knocks_from_another_place=counts["knocks_elsewhere"],
                  controller_packets=counts["pads"], seconds_to_first_knock=None if first_knock is None or named_first is None else round(first_knock - named_first, 2))
    say("%d rings sent; %d knocks came (%d of them opening packets, %d from another place than the one named); %d controller packets" % (
        counts["rings"], counts["knocks"], counts["openers"], counts["knocks_elsewhere"], counts["pads"]))
    if client:
        bye = bytearray(9)
        bye[0:4] = MARK
        bye[4] = BYE
        struct.pack_into("<I", bye, 5, session)
        for _ in range(3):
            try:
                sock.sendto(bye, client)
            except OSError:
                pass
    post(meet + "/stop", {"code": code, "secret": args.secret}, 3.0)
    say("RESULT: %s" % ("the caller got in" if report["connected"] else "NO caller got in"))
    return done(0 if report["connected"] else 2)


if __name__ == "__main__":
    sys.exit(main())
