"""Test: a stand-in for the friend's game in an online game, for a PC that has no game.

The real test of online play needs two PCs in two homes. A machine somewhere on the internet can be the second home,
but it has no copy of the game and no game data, and must not have: so this program speaks the friend's side of the
link (src\\game\\net.cpp: the knocks and rings, the controller packets with the friend's report, and everything the
host's game sends) and counts what arrives. It needs Python and nothing else.

    python robotfriend.py --code WOLF-4271 --seconds 120

What it does, in the game's own order: asks three address servers how its socket looks from outside, shows the code to
the meeting point and leaves its address there, knocks at the host's game until that answers, then sends a
controller two hundred times a second and takes what comes: the parts of the pictures (put together and checked
against their check sums; a lost part is counted, and whether the repair packets that came would have mended it),
the sound, the host's state, the timing answers. Its report at the end has no addresses in it.

  --code CODE        the host's invite code
  --meet URL         the meeting point (default: the game's own)
  --stun LIST        address servers "host:port,host:port,..." (default: the game's own three)
  --bind ADDRESS     this side's address (tests on one PC: 127.0.0.3, behind tools\\natsim.py's router B)
  --port N           this side's port (0: any)
  --seconds N        how long to stay after the host's game answered
  --call N           how long to call before giving up (30, as the game)
  --window WxH       the window the friend's game would have (the picture's shape and most rows)
  --presses LIST     "seconds:buttons:seconds held,..." counted from the first picture of a level in play, with the
                     names of the game's test scripts (LS LSD LSL LSR RS RSD RSL RSR A B X Y LT RT START BACK ...)
  --end bye|silent   how it goes: says goodbye as the game does, or just stops sending
  --silence A:B      nothing is sent from second A to second B after the first picture (the line is cut one way)
  --second-knock     once in, knocks at the host from a second socket as well (see the end of the report)
  --private          no address at all in what it prints, only the port numbers (a run whose output others could read)
  --name NAME        the PC name it shows (ROBOT)
  --out FILE         the report as JSON, too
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
import zlib

MARK = b"S2T1"
PROTOCOL = 3
PAD, PART, SOUND, BYE, STATE, ECHO, REPAIR, REFUSE, RUMBLE, KNOCK, RING = 1, 2, 4, 5, 8, 9, 11, 13, 14, 15, 16
CHUNK, PART_HEAD = 1200, 34
BUTTONS = {"UP": 1, "DOWN": 2, "LEFT": 4, "RIGHT": 8, "START": 16, "BACK": 32, "L3": 64, "R3": 128}
ANALOG = {"A": 0, "B": 1, "X": 2, "Y": 3, "BLACK": 4, "WHITE": 5, "LT": 6, "RT": 7}
STICKS = {"LS": (1, 32767), "LSD": (1, -32767), "LSL": (0, -32767), "LSR": (0, 32767),
          "RS": (3, 32767), "RSD": (3, -32767), "RSL": (2, -32767), "RSR": (2, 32767)}
REFUSALS = {1: "another version of the game", 2: "somebody is in already", 3: "that game is not hosting", 4: "the code is not that game's"}


def ms_now():
    return int(time.monotonic() * 1000) & 0xFFFFFFFF


def key_of(code):
    h = 1469598103934665603
    for c in ("S2 invite " + code).encode():
        h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h or 1


PRIVATE = False


def shown(addr):
    """an address for the report: a loopback or home address whole, any other without its second half"""
    ip, port = addr
    if PRIVATE:
        return "(an address):%d" % port
    p = ip.split(".")
    home = p[0] in ("127", "10") or (p[0] == "192" and p[1] == "168") or (p[0] == "172" and 16 <= int(p[1]) <= 31)
    return "%s:%d" % (ip, port) if home else "%s.%s.x.x:%d" % (p[0], p[1], port)


def resolve(text, default_port):
    host, _, port = text.strip().rpartition(":")
    if not host:
        host, port = text.strip(), default_port
    try:
        return (socket.gethostbyname(host), int(port))
    except OSError:
        return None


def stun(sock, servers, tries=3):
    """each server's answer: this socket's address as the server saw it (None: no answer)"""
    answers = [None] * len(servers)
    ids = [bytes(random.getrandbits(8) for _ in range(12)) for _ in servers]
    for attempt in range(tries):
        for i, s in enumerate(servers):
            if s and answers[i] is None:
                sock.sendto(b"\x00\x01\x00\x00\x21\x12\xa4\x42" + ids[i], s)
        end = time.monotonic() + 1.0
        while time.monotonic() < end and any(a is None and s for a, s in zip(answers, servers)):
            r, _, _ = select.select([sock], [], [], max(0.0, end - time.monotonic()))
            if not r:
                break
            try:
                data, src = sock.recvfrom(2048)
            except OSError:
                continue
            if len(data) < 20 or data[0:2] != b"\x01\x01" or data[4:8] != b"\x21\x12\xa4\x42":
                continue
            for i in range(len(servers)):
                if data[8:20] != ids[i]:
                    continue
                at = 20
                while at + 4 <= len(data):
                    kind, size = struct.unpack("!HH", data[at:at + 4])
                    if kind == 0x0020 and size >= 8 and data[at + 5] == 1:
                        port = struct.unpack("!H", data[at + 6:at + 8])[0] ^ 0x2112
                        ip = bytes(a ^ b for a, b in zip(data[at + 8:at + 12], b"\x21\x12\xa4\x42"))
                        answers[i] = (socket.inet_ntoa(ip), port)
                    at += 4 + size + (-size % 4)
        if all(a is not None or not s for a, s in zip(answers, servers)):
            break
    return answers


def post(url, body, timeout=6.0):
    """(status, answer as a dict); status 0: no answer"""
    data = json.dumps(body).encode()
    req = urllib.request.Request(url, data=data, headers={"content-type": "application/json", "user-agent": "S2-coop"}, method="POST")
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


def addr_of(text):
    ip, _, port = text.rpartition(":")
    return (ip, int(port))


class Presses:
    def __init__(self, text):
        self.list = []
        for item in [p for p in text.split(",") if p.strip()]:
            f = item.strip().split(":")
            self.list.append((float(f[0]), f[1], float(f[2]) if len(f) > 2 else 0.15))

    def pad(self, t):
        buttons, analog, sticks = 0, [0] * 8, [0, 0, 0, 0]
        if t is None:
            return buttons, analog, sticks
        for at, names, held in self.list:
            if not (at <= t < at + held):
                continue
            for n in names.split("+"):
                if n in BUTTONS:
                    buttons |= BUTTONS[n]
                elif n in ANALOG:
                    analog[ANALOG[n]] = 255
                elif n in STICKS:
                    sticks[STICKS[n][0]] = STICKS[n][1]
        return buttons, analog, sticks


class Picture:
    __slots__ = ("parts", "last_len", "got", "data", "flags", "crc", "w", "h", "made", "repairs", "first")

    def __init__(self, parts, last_len, flags, crc, w, h, made, now):
        self.parts, self.last_len, self.flags, self.crc, self.w, self.h, self.made = parts, last_len, flags, crc, w, h, made
        self.got = {}
        self.repairs = {}   # (first part of the group, step) -> set of which (0 P, 1 Q)
        self.first = now


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--code", required=True)
    ap.add_argument("--meet", default="https://s2-meet.meeting-point.workers.dev")
    ap.add_argument("--stun", default="stun.l.google.com:19302,stun.cloudflare.com:3478,stun1.l.google.com:19302")
    ap.add_argument("--bind", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--seconds", type=float, default=60)
    ap.add_argument("--call", type=float, default=30)
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--rate", type=int, default=0, help="the pictures a second he asks for (0: does not say, sixty)")
    ap.add_argument("--unpack", type=float, default=3.0, help="how many ms he says a picture takes to unpack (with --rate)")
    ap.add_argument("--video", default="", help="a file for the video he gets: each unit with its size, number, width and height in front")
    ap.add_argument("--presses", default="")
    ap.add_argument("--end", default="bye")
    ap.add_argument("--silence", default="")
    ap.add_argument("--second-knock", action="store_true")
    ap.add_argument("--again", type=float, default=0)
    ap.add_argument("--opener-ttl", type=int, default=4)
    ap.add_argument("--open-hold", type=float, default=17.0)
    ap.add_argument("--private", action="store_true")
    ap.add_argument("--name", default="ROBOT")
    ap.add_argument("--out", default="")
    args = ap.parse_args()
    global PRIVATE
    PRIVATE = args.private

    lines = []

    def say(text):
        line = "%8.2f  %s" % (time.monotonic() - t0, text)
        lines.append(line)
        print(line, flush=True)

    t0 = time.monotonic()
    report = {"connected": False}
    cw, ch = [int(v) for v in args.window.lower().split("x")]
    presses = Presses(args.presses)
    silence = [float(v) for v in args.silence.split(":")] if args.silence else None
    code = args.code.strip().upper()
    key = key_of(code)
    session = random.getrandbits(32) or 1
    instance = random.getrandbits(32) or 1

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
    sock.bind((args.bind, args.port))
    sock.setblocking(False)

    # ---- how this socket looks from outside
    servers = [resolve(s, 3478) for s in args.stun.split(",") if s.strip()] if args.stun != "off" else []
    answers = stun(sock, servers) if servers else []
    got = [a for a in answers if a]
    kind = 3 if not got else (2 if len(set(got)) > 1 else 1)
    mine = got[0] if got else None
    report["own_side"] = {1: "one outside port for every destination", 2: "another outside port for each destination", 3: "no answer from the address servers"}[kind]
    report["own_port_kept"] = bool(got) and got[0][1] == sock.getsockname()[1]
    report["own_ports_seen"] = sorted({a[1] for a in got})
    say("this side from outside: %s%s" % (report["own_side"], (" (" + ", ".join(shown(a) for a in got) + ")") if got else ""))

    # ---- the meeting point: where the host is, and this side's address for it
    host_addr = None
    lan = None
    meet = args.meet.rstrip("/")
    asked = 0.0
    meet_first = None

    def ask_meet(leave=True):
        nonlocal host_addr, lan, meet_first
        body = {"code": code}
        if mine and leave:
            body["addr"] = "%s:%d" % mine
        status, answer = post(meet + "/join", body)
        if meet_first is None:
            meet_first = status
            say("the meeting point answers %d%s" % (status, "" if status == 200 else " " + json.dumps(answer)))
        if status == 200 and "host" in answer:
            new = addr_of(answer["host"])
            if new != host_addr:
                say("the meeting point says the host's game is at %s%s" % (shown(new), " (and on this side's own network too)" if answer.get("lan") else ""))
            host_addr = new
            lan = addr_of(answer["lan"]) if answer.get("lan") else None
        return status

    # (as the game does since 2026-12-23: this side's own address is not left with the first question; it is left when
    # this side's opening packets have gone out, see below. --opener-ttl 0: the old way, everything at once.)
    counting = kind == 2 and max(a[1] for a in got) - min(a[1] for a in got) <= 16
    careful = args.opener_ttl > 0 and (kind == 1 or counting)     # (a side that cannot be rung has nothing to open: the game's rule)
    status = ask_meet(leave=not careful)
    asked = time.monotonic()
    report["meeting_point"] = status
    if status != 200:
        report["end"] = "the meeting point does not know the code" if status == 404 else "the meeting point gave no answer"
        say(report["end"])
        return finish(report, lines, args)

    # ---- knocking until the host's game answers
    full_life = sock.getsockopt(socket.IPPROTO_IP, socket.IP_TTL)

    def knock(to, s=sock, life=0):
        """life: 0 a knock that travels the whole way; else an opening packet that lives for so many hops"""
        pkt = bytearray(24)
        pkt[0:4] = MARK
        pkt[4], pkt[5], pkt[6], pkt[7] = KNOCK, PROTOCOL, 1 if kind == 2 else 0, life
        struct.pack_into("<QII", pkt, 8, key, session, instance)
        try:
            if life:
                s.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, life)
            s.sendto(pkt, to)
        except OSError:
            pass
        finally:
            if life:
                s.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, full_life)

    def home(addr):
        a, b = [int(x) for x in addr[0].split(".")[:2]]
        return (a == 10 or (a == 172 and 16 <= b <= 31) or (a == 192 and b == 168) or a == 169) and not args.bind.startswith("127.")

    host = None
    host_name = ""
    called = time.monotonic()
    knocked = probed = 0.0
    refused = None
    in_level_at_ring = False
    heard = dict(calls_named=0, calls_elsewhere=0, other=0, knocks=0, openers=0)
    named = host_addr
    told = None if careful else called     # when this side's address was left for the host
    first_ring = None                      # when the host's first ring came
    holding = careful
    if careful:
        say("this side's first knocks live for %d hops: they open this side's router and go no further" % args.opener_ttl)
    while host is None and time.monotonic() - called < args.call and refused is None:
        now = time.monotonic()
        if careful and told is None and now - called >= 0.3:
            ask_meet()
            asked = told = now
            say("this side's address is left for the host")
        elif told is not None and now - asked >= 3.0:
            asked = now
            ask_meet()
        if holding and (first_ring is not None or now - (told if told is not None else called) >= args.open_hold):
            holding = False
            report["opening"] = {"opening_packets": heard["openers"], "ended_by": "the host's first ring" if first_ring is not None else "the wait running out",
                                 "seconds_after_the_host_was_known": round((first_ring if first_ring is not None else now) - called, 2)}
            say("%s: this side's knocks travel the whole way now (%d opening packets had gone out)" % (
                ("the host's game is heard %.2f s after its address was known" % (first_ring - called)) if first_ring is not None else
                ("nothing from the host's game %.0f s after this side's address was left" % args.open_hold), heard["openers"]))
        if now - knocked >= (0.05 if now - called < 3 else 0.1):
            knocked = now
            places = [p for p in (host_addr, lan) if p]
            for p in places:
                life = args.opener_ttl if holding and not home(p) else 0
                knock(p, life=life)
                heard["openers" if life else "knocks"] += 1
            if kind != 2 and host_addr and (holding or now - called > 1.0) and now - called < 20.0 and now - probed >= 0.2:
                probed = now
                for d in range(1, 7):
                    if host_addr[1] + d <= 65535:
                        knock((host_addr[0], host_addr[1] + d), life=args.opener_ttl if holding else 0)
        r, _, _ = select.select([sock], [], [], 0.01)
        while r:
            try:
                data, src = sock.recvfrom(2048)
            except OSError:
                break
            if len(data) < 5 or data[0:4] != MARK:
                heard["other"] += 1
                continue
            if data[4] == RING and len(data) >= 48:
                rkey, rsession, rinstance = struct.unpack_from("<QII", data, 8)
                if rkey != key or rinstance == instance:
                    heard["other"] += 1
                    continue
                heard["calls_named" if src == named else "calls_elsewhere"] += 1
                if first_ring is None:
                    first_ring = time.monotonic()
                flags = data[6]
                host_name = data[24:44].split(b"\0")[0].decode("latin-1")
                if data[5] != PROTOCOL:
                    refused = "another version of the game"
                elif flags & 2:
                    refused = "somebody is in already"
                elif (flags & 1) and rsession == session:
                    host = src
                    in_level_at_ring = bool(flags & 4)
                elif not (flags & 1):
                    if src != host_addr:
                        say("the host's game calls this side from %s: knocks go there too" % shown(src))
                        host_addr = src
            elif data[4] == REFUSE and len(data) >= 7:
                refused = REFUSALS.get(data[5], "refused (%d)" % data[5])
    if host is None:
        report["end"] = ("refused: " + refused) if refused else "the host's game never answered in %.0f s: no direct connection" % args.call
        say(report["end"])
        post(meet + "/join", {"code": code, "addr": "0.0.0.0:0"}, 3.0)
        # what did arrive, and is this side's outside port still the one the host's game was told?
        again = [a for a in (stun(sock, servers) if servers else []) if a]
        report["while_calling"] = {"opening_packets_sent": heard["openers"], "knocks_sent": heard["knocks"], "calls_from_the_named_place": heard["calls_named"], "calls_from_elsewhere": heard["calls_elsewhere"],
                                   "other_packets": heard["other"], "own_outside_address_afterwards": "no answer" if not again else "as before" if again[0] == mine else "changed"}
        say("while calling: %d knocks sent; %d calls of the host's game came from the place the meeting point named, %d from elsewhere, %d other packets; this side's outside address is %s afterwards" % (
            heard["knocks"], heard["calls_named"], heard["calls_elsewhere"], heard["other"], report["while_calling"]["own_outside_address_afterwards"]))
        return finish(report, lines, args)
    answered = time.monotonic()
    report["connected"] = True
    report["answered_after_s"] = round(answered - called, 2)
    report["answer_from_expected_place"] = host == host_addr
    report["host_name"] = host_name
    say("%s answers from %s after %.2f s of knocking%s" % (host_name or "the host's game", shown(host), answered - called, "" if host == host_addr else " (another place than the meeting point named)"))

    second = None
    if args.second_knock:
        second = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        second.bind((args.bind, 0))
        second.setblocking(False)

    # ---- in: the controller out, everything else in
    seq = 0
    sent_ms = {}
    key_asks = 0
    pictures = {}          # id -> Picture
    shown_id = 0
    stats = dict(parts=0, repairs=0, bytes=0, whole=0, mended_would=0, lost=0, bad_sum=0, keys=0, video=0, jpeg=0, sound=0, sound_missing=0, states=0, echoes=0, rumbles=0, strangers=0)
    sizes = {}
    trips = []
    gaps = []              # ms between two whole pictures
    ages = []              # ms from the host's clock to here, less the clock's offset
    per5 = []
    five = dict(at=time.monotonic(), whole=0, lost=0, bytes=0, sound=0)
    last_whole = None
    last_packet = time.monotonic()
    quiet_most = 0.0
    sound_next = None
    state = dict(flags=0, rows=0, quality=0, video=0)
    flags_seen = []
    level_since = None
    first_picture = None
    offset = None          # host clock - my clock, ms
    trip_best = None
    lost_window = []
    lost_percent = 0
    queue = 0.0
    transit_best = None
    ended = None
    second_knocked = 0.0
    second_ring = False
    pad_sent = time.monotonic()
    report_at = time.monotonic()
    # --again N: so long after the first picture (after the answer, if the host has no level in play) the socket in
    # use is given up as dead, as a port whose conversation a router has put on another outside port. From then on,
    # as the game does (src\game\net.cpp, "A call never goes out twice from one port"): a socket `old` sends what
    # the game's port of before goes on sending (the controller, saying that nothing is heard, and a knock ten times
    # a second), from a place the host's router has never sent to, as after such a change; and the call is made
    # again from a new socket, the careful way: where is the host now, opening packets, this side's new address
    # for the host, knocks when its ring comes. The answer makes the new socket the one in use.
    phase = 0              # 1: the call made again is on its way
    again_done = False
    again_at = None
    old = None
    host_old = None
    called2 = told2 = ring2 = None
    asked2 = knocked2 = probed2 = old_knocked = 0.0
    holding2 = False
    openers2 = 0

    video_file = open(args.video, "wb") if args.video else None

    def complete(pid, p, now, mended):
        nonlocal shown_id, last_whole, key_asks, first_picture, lost_percent, queue, transit_best
        data = b"".join(p.got[i] for i in range(p.parts)) if not mended else None
        if data is not None and (zlib.crc32(data) & 0xFFFFFFFF) != p.crc:
            stats["bad_sum"] += 1
            return
        lost_now = min(pid - shown_id - 1, 1000) if shown_id and pid > shown_id + 1 else 0
        stats["lost"] += lost_now
        five["lost"] += lost_now
        if lost_now and (p.flags & 1) and not (p.flags & 2):
            key_asks = (key_asks + 1) & 0xFF      # (video builds on the picture before: a key picture is asked for)
        shown_id = pid
        stats["whole"] += 1
        five["whole"] += 1
        if p.flags & 1:
            stats["video"] += 1
            if video_file and data is not None:
                video_file.write(struct.pack("<IIHH", len(data), pid, p.w, p.h) + data)
            if p.flags & 2:
                stats["keys"] += 1
        else:
            stats["jpeg"] += 1
        sizes["%dx%d" % (p.w, p.h)] = sizes.get("%dx%d" % (p.w, p.h), 0) + 1
        if last_whole is not None:
            gaps.append((now - last_whole) * 1000.0)
        last_whole = now
        if first_picture is None:
            first_picture = now
            say("the first picture is in (%d x %d, %s) %.2f s after the answer" % (p.w, p.h, "video" if p.flags & 1 else "JPEG", now - answered))
        if report.get("again") and "first_picture_after_s" not in report["again"]:
            report["again"]["first_picture_after_s"] = round(now - again_at, 2)
            say("the first picture by the new port is in %.2f s after the old one was given up" % (now - again_at))
        transit = (ms_now() - p.made) & 0xFFFFFFFF
        transit = transit - (1 << 32) if transit >= (1 << 31) else transit
        if offset is not None:
            ages.append(transit + offset)
        transit_best = transit if transit_best is None else min(transit_best, transit)
        queue += ((transit - transit_best) - queue) / 8.0
        lost_window.append((now, lost_now))
        while lost_window and now - lost_window[0][0] > 2.0:
            lost_window.pop(0)
        lost_sum = sum(l for _, l in lost_window)
        lost_percent = min(100, lost_sum * 100 // (lost_sum + len(lost_window)))
        for old in [k for k in pictures if ((k - pid) & 0xFFFFFFFF) >= (1 << 31) or k == pid]:
            del pictures[old]

    while ended is None:
        now = time.monotonic()
        t_in = None if first_picture is None else now - first_picture
        t_level = None if level_since is None else now - level_since
        if now - answered >= args.seconds:
            ended = "the test's time is up"
            break
        cut = silence is not None and t_in is not None and silence[0] <= t_in < silence[1]
        # the controller, every 4 ms
        if now - pad_sent >= 0.004:
            pad_sent = now
            seq += 1
            buttons, analog, sticks = presses.pad(t_level)
            t = ms_now() or 1
            sent_ms[seq & 1023] = t
            pkt = bytearray(76 if args.rate else 72)
            if args.rate:
                struct.pack_into("<HH", pkt, 72, args.rate, int(args.unpack * 10))
            pkt[0:4] = MARK
            pkt[4], pkt[5] = PAD, PROTOCOL
            struct.pack_into("<IH", pkt, 6, seq, buttons)
            pkt[12:20] = bytes(analog)
            struct.pack_into("<hhhh", pkt, 20, *sticks)
            pkt[28], pkt[29] = 1 | (2 if phase else 0), key_asks      # (2: nothing from the host is heard)
            pkt[30], pkt[31], pkt[32], pkt[33] = 0, 100, 100, 0
            trip = int(sorted(trips[-16:])[len(trips[-16:]) // 2]) if trips else 0
            struct.pack_into("<HHBBHHII", pkt, 34, cw, ch, lost_percent, 4, min(int(max(queue, 0)), 65535), min(trip, 65535), t, session)
            name = args.name.encode("latin-1", "replace")[:20]
            pkt[52:52 + len(name)] = name
            if not cut:
                try:
                    (old if phase else sock).sendto(pkt, host_old if phase else host)
                except OSError:
                    pass
            if seq % 250 == 0 and not cut and not phase:
                knock(host, sock)   # (one a second, as the game: the place stays known if an address changes)
        base = first_picture if first_picture is not None else (answered if now - answered > 8 else None)
        if args.again and not again_done and base is not None and now - base >= args.again:
            again_done = True
            again_at = now
            say("the port in use is given up as dead; the call is made again from a new one, and a third socket sends what the game's port of before goes on sending")
            try:
                sock.close()
            except OSError:
                pass
            old = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            old.bind((args.bind, 0))
            old.setblocking(False)
            new = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            new.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
            new.bind((args.bind, 0))
            new.setblocking(False)
            host_old = host
            sock = new
            got2 = [a for a in (stun(new, servers, 2) if servers else []) if a]
            mine = got2[0] if got2 else None
            host_addr = None
            ask_meet(leave=False)
            called2 = time.monotonic()
            told2 = ring2 = None
            holding2 = bool(mine) and args.opener_ttl > 0
            knocked2 = probed2 = 0.0
            phase = 1
            say("the meeting point %s; the new port's knocks %s" % ("says where the host's game is" if host_addr else "does NOT say where the host's game is",
                                                                    ("live for %d hops at first" % args.opener_ttl) if holding2 else "travel the whole way from the start"))
        if phase == 1:
            now = time.monotonic()
            if now - old_knocked >= 0.1:
                old_knocked = now
                knock(host_old, old)
            if told2 is None and now - called2 >= 0.3:
                ask_meet()
                told2 = asked2 = now
                say("this side's new address is left for the host")
            elif told2 is not None and now - asked2 >= 1.0:
                asked2 = now
                ask_meet()
            if holding2 and (ring2 is not None or now - (told2 if told2 is not None else called2) >= args.open_hold):
                holding2 = False
                say("%s: the new port's knocks travel the whole way now (%d opening packets had gone out)" % (
                    ("the host's game is heard %.2f s after the old port was given up" % (ring2 - again_at)) if ring2 is not None else "nothing from the host's game in time", openers2))
            if host_addr and now - knocked2 >= 0.05:
                knocked2 = now
                life = args.opener_ttl if holding2 and not home(host_addr) else 0
                knock(host_addr, sock, life)
                openers2 += 1 if life else 0
                if (holding2 or now - called2 > 1.0) and now - probed2 >= 0.2:
                    probed2 = now
                    for d in range(1, 7):
                        if host_addr[1] + d <= 65535:
                            knock((host_addr[0], host_addr[1] + d), sock, life)
            if now - again_at > 40.0:
                ended = "the call made again from a new port never got through"
        if second is not None and first_picture is not None and now - second_knocked >= 0.25 and now - first_picture < 6.0:
            second_knocked = now
            knock(host, second)
        r, _, _ = select.select([sock] + ([second] if second else []), [], [], 0.002)
        for s in r:
            for _ in range(256):
                try:
                    data, src = s.recvfrom(2048)
                except OSError:
                    break
                now = time.monotonic()
                if s is second:
                    if len(data) >= 48 and data[0:4] == MARK and data[4] == RING:
                        second_ring = True
                    continue
                if len(data) < 5 or data[0:4] != MARK:
                    continue
                if phase == 1:
                    if data[4] == RING and len(data) >= 48:
                        rkey, rsession, rinstance = struct.unpack_from("<QII", data, 8)
                        if rkey == key and rinstance != instance:
                            if ring2 is None:
                                ring2 = now
                            if (data[6] & 1) and rsession == session:
                                report["again"] = {"answered_after_s": round(now - again_at, 2), "answer_from_the_place_the_meeting_point_named": src == host_addr,
                                                   "opening_packets": openers2}
                                say("the host's game answers the call from the new port %.2f s after the old one was given up%s" % (
                                    now - again_at, "" if src == host_addr else " (from another place than the meeting point named)"))
                                host = src
                                phase = 0
                                quiet_most = max(quiet_most, now - last_packet)
                                last_packet = now
                                try:
                                    old.close()
                                except OSError:
                                    pass
                            elif not (data[6] & 1) and src != host_addr:
                                host_addr = src
                    continue
                if src != host:
                    stats["strangers"] += 1
                    continue
                quiet_most = max(quiet_most, now - last_packet)
                last_packet = now
                kind_in = data[4]
                stats["bytes"] += len(data)
                five["bytes"] += len(data)
                if kind_in == SOUND:
                    stats["sound"] += 1
                    five["sound"] += 1
                    if len(data) >= 9:
                        n = struct.unpack_from("<I", data, 5)[0]
                        if sound_next is not None and n > sound_next:
                            stats["sound_missing"] += min(n - sound_next, 1000)
                        if sound_next is None or n >= sound_next:
                            sound_next = n + 1
                elif kind_in == ECHO and len(data) >= 17:
                    stats["echoes"] += 1
                    eseq, mine_ms, host_ms = struct.unpack_from("<III", data, 5)
                    t = ms_now()
                    trip = (t - mine_ms) & 0xFFFFFFFF
                    if trip <= 5000:
                        trips.append(trip)
                        if trip_best is None or trip <= trip_best + 2:
                            trip_best = trip
                            offset = ((t - trip // 2) - host_ms) & 0xFFFFFFFF
                            offset = offset - (1 << 32) if offset >= (1 << 31) else offset
                elif kind_in == STATE and len(data) >= 24:
                    if struct.unpack_from("<I", data, 20)[0] != session:
                        continue
                    stats["states"] += 1
                    f = data[6]
                    if f != state["flags"] or not flags_seen:
                        words = [w for bit, w in ((1, "a level is in play"), (2, "a scene"), (4, "paused"), (8, "paused by Player 2")) if f & bit] or ["no level in play"]
                        flags_seen.append((round(now - answered, 1), ", ".join(words)))
                        say("the host's game: " + ", ".join(words))
                        if (f & 1) and not (state["flags"] & 1):
                            level_since = now
                        if not (f & 1):
                            level_since = None
                    state["flags"], state["rows"], state["quality"], state["video"] = f, struct.unpack_from("<H", data, 12)[0], data[14], data[15]
                elif kind_in == RUMBLE:
                    stats["rumbles"] += 1
                elif kind_in == BYE and len(data) >= 9:
                    if struct.unpack_from("<I", data, 5)[0] == session:
                        ended = "the host's game ended it"
                elif kind_in in (PART, REPAIR) and len(data) >= PART_HEAD:
                    pid, w, h, parts, part, size, last_len, made, tag = struct.unpack_from("<IHHHHHHII", data, 5)
                    flags = data[29]
                    crc = struct.unpack_from("<I", data, 30)[0]
                    if shown_id and ((pid - shown_id) & 0xFFFFFFFF) >= (1 << 31) or pid == shown_id:
                        continue
                    if not parts or parts > 4096 or part >= parts:
                        continue
                    p = pictures.get(pid)
                    if p is None:
                        if len(pictures) > 8:
                            del pictures[min(pictures)]
                        p = pictures[pid] = Picture(parts, last_len, flags, crc, w, h, made, now)
                    if kind_in == PART:
                        stats["parts"] += 1
                        if part not in p.got:
                            p.got[part] = bytes(data[PART_HEAD:PART_HEAD + size])
                    else:
                        stats["repairs"] += 1
                        step = (size >> 8) & 0x7F
                        p.repairs.setdefault((part, step), set()).add(1 if size & 0x8000 else 0)
                    if len(p.got) == p.parts:
                        complete(pid, p, now, False)
                    elif p.repairs:
                        # would the repair packets that came mend it? (each group: as many missing parts as it has
                        # repair packets, two at most)
                        step = next(iter(p.repairs))[1]
                        ok = step > 0
                        for g in range(step if ok else 0):
                            missing = sum(1 for i in range(g, p.parts, step) if i not in p.got)
                            if missing > len(p.repairs.get((g, step), ())):
                                ok = False
                                break
                        if ok:
                            stats["mended_would"] += 1
                            complete(pid, p, now, True)
        now = time.monotonic()
        if now - last_packet > 45.0:
            ended = "nothing came from the host's game for 45 s"
        if now - five["at"] >= 5.0:
            per5.append((five["whole"], five["lost"], round(five["bytes"] / 5.0 / 1024.0), five["sound"]))
            five = dict(at=now, whole=0, lost=0, bytes=0, sound=0)
        if now - report_at >= 15.0:
            report_at = now
            say("so far: %d pictures whole, %d lost, %d sound packets, there and back %s ms" % (stats["whole"], stats["lost"], stats["sound"], ("%.0f" % sorted(trips)[len(trips) // 2]) if trips else "?"))

    # ---- the end
    if args.end == "bye" and ended != "the host's game ended it":
        bye = MARK + bytes([BYE]) + struct.pack("<I", session)
        for _ in range(3):
            try:
                sock.sendto(bye, host)
            except OSError:
                pass
        post(meet + "/join", {"code": code, "addr": "0.0.0.0:0"}, 3.0)
    stayed = time.monotonic() - answered

    def spread(values):
        if not values:
            return None
        v = sorted(values)
        return {"median": round(v[len(v) // 2], 1), "nine in ten under": round(v[int(len(v) * 0.9)], 1), "worst": round(v[-1], 1)}

    report.update({
        "end": ended, "stayed_s": round(stayed, 1), "in_a_level_when_it_answered": in_level_at_ring,
        "first_picture_after_s": None if first_picture is None else round(first_picture - answered, 2),
        "pictures_whole": stats["whole"], "pictures_lost": stats["lost"], "pictures_the_repair_packets_would_mend": stats["mended_would"],
        "wrong_check_sums": stats["bad_sum"], "key_pictures": stats["keys"], "video": stats["video"], "jpeg": stats["jpeg"], "picture_sizes": sizes,
        "parts": stats["parts"], "repair_packets": stats["repairs"], "kB_a_second": round(stats["bytes"] / max(stayed, 0.1) / 1024.0),
        "sound_packets": stats["sound"], "sound_packets_missing": stats["sound_missing"], "state_packets": stats["states"],
        "timing_answers": stats["echoes"], "rumble_packets": stats["rumbles"], "packets_from_elsewhere": stats["strangers"],
        "there_and_back_ms": spread(trips), "ms_between_pictures": spread(gaps),
        # (a picture's age is read off the host's clock: only two programs on one PC share one)
        "picture_age_ms": spread(ages) if args.bind.startswith("127.") else "not measured between two PCs",
        "longest_quiet_s": round(quiet_most, 2), "controller_packets_sent": seq,
        "each_5_s (pictures, lost, kB a second, sound packets)": per5, "host_states": flags_seen,
        "host_rows_and_quality_at_the_end": [state["rows"], state["quality"], "video" if state["video"] else "JPEG"],
    })
    if args.second_knock:
        report["a_knock_from_a_second_port_was_answered"] = second_ring
    say("end: %s; %d pictures whole, %d lost, %d more the repair packets would mend, %d wrong check sums; %d sound packets, %d missing" % (
        ended, stats["whole"], stats["lost"], stats["mended_would"], stats["bad_sum"], stats["sound"], stats["sound_missing"]))
    return finish(report, lines, args)


def finish(report, lines, args):
    text = json.dumps(report, indent=1)
    print(text, flush=True)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n" + text + "\n")
    return 0 if report.get("connected") else 2


if __name__ == "__main__":
    sys.exit(main())
