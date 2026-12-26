"""Test: can two networks reach each other directly, by sending to each other at the same moment?

The plain question under online play, without the game: two copies of this program, one in each network, find each
other through the game's meeting point exactly as the games do (each asks address servers how its socket looks from
outside and leaves that with the meeting point), then both send small packets to each other for a while and count
what arrives, and from where. Each packet carries what its sender has received so far, so either side's report has
both directions in it. Neither prints an address.

    python punchtest.py --role host --code-file code.txt        (this side makes an invite code)
    python punchtest.py --role join --code WOLF-4271            (the other side, with that code)

  --port N       this side's port (0: any)
  --seconds N    how long the two send to each other (25)
  --hold N       for the first N seconds this side does not send to the other (0), unless it hears the other first
  --opener-ttl N while it holds, this side sends all the same, but packets that only live for N hops: they open this
                 side's own router for the other side's packets and die before they reach the other side's router
  --strict       hold for the whole time even when the other side is heard
  --secret HEX   (host) with --code: take over a code that was made elsewhere with this secret
  --dummy ADDR   (join) wait until the host's address is no longer this one (the code was made elsewhere)
  --trace        say what kind of address each of the first hops towards the internet has
  --second N     from this second on a second socket of this side sends too, from another port that the other side
                 has never sent to (0: never): what arrives from it shows whom the other side's router lets in
  --meet URL     the meeting point (the game's own)
  --stun LIST    address servers (the game's own three)
  --wait N       how long the host waits for the other side to show the code (180)

Exit code 0: packets arrived in both directions.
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

MARK = b"S2PT"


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


def resolve(text):
    host, _, port = text.strip().rpartition(":")
    try:
        return (socket.gethostbyname(host), int(port))
    except OSError:
        return None


def kind_of(ip):
    try:
        a, b = [int(x) for x in ip.split(".")[:2]]
    except ValueError:
        return "?"
    if a == 10 or (a == 172 and 16 <= b <= 31) or (a == 192 and b == 168):
        return "private"
    if a == 100 and 64 <= b <= 127:
        return "provider-shared"
    return "public"


def trace(target, hops=8):
    """The kinds of the first hops' addresses ("private", "provider-shared", "public", "silent"), without admin rights."""
    out = []
    if sys.platform == "win32":
        import ctypes
        from ctypes import wintypes

        class Opt(ctypes.Structure):
            _fields_ = [("Ttl", ctypes.c_ubyte), ("Tos", ctypes.c_ubyte), ("Flags", ctypes.c_ubyte), ("OptionsSize", ctypes.c_ubyte), ("OptionsData", ctypes.c_void_p)]

        class Reply(ctypes.Structure):
            _fields_ = [("Address", ctypes.c_uint32), ("Status", ctypes.c_ulong), ("RoundTripTime", ctypes.c_ulong), ("DataSize", ctypes.c_ushort),
                        ("Reserved", ctypes.c_ushort), ("Data", ctypes.c_void_p), ("Options", Opt)]
        lib = ctypes.WinDLL("iphlpapi.dll")
        lib.IcmpCreateFile.restype = wintypes.HANDLE
        lib.IcmpCloseHandle.argtypes = [wintypes.HANDLE]
        lib.IcmpSendEcho.argtypes = [wintypes.HANDLE, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_ushort, ctypes.POINTER(Opt), ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong]
        lib.IcmpSendEcho.restype = ctypes.c_ulong
        h = lib.IcmpCreateFile()
        dest = struct.unpack("<I", socket.inet_aton(target))[0]
        for ttl in range(1, hops + 1):
            opt = Opt(ttl, 0, 0, 0, None)
            buf = ctypes.create_string_buffer(ctypes.sizeof(Reply) + 64)
            if lib.IcmpSendEcho(h, dest, b"S2", 2, ctypes.byref(opt), buf, len(buf), 400) == 0:
                out.append("silent")
                continue
            r = Reply.from_buffer_copy(buf.raw[:ctypes.sizeof(Reply)])
            out.append(kind_of(socket.inet_ntoa(struct.pack("<I", r.Address))) + (" (the target)" if r.Status == 0 else ""))
            if r.Status == 0:
                break
        lib.IcmpCloseHandle(h)
    else:
        import re
        import subprocess
        for tool in (["tracepath", "-n", "-m", str(hops), target], ["traceroute", "-n", "-m", str(hops), "-q", "1", "-w", "1", target]):
            try:
                text = subprocess.run(tool, capture_output=True, text=True, timeout=40).stdout
            except Exception:
                continue
            seen = {}
            for line in text.splitlines():
                m = re.match(r"\s*(\d+)[:?]?\s+(.*)", line)
                if not m or int(m.group(1)) < 1 or int(m.group(1)) > hops:
                    continue
                ip = re.search(r"(\d{1,3}(?:\.\d{1,3}){3})", m.group(2))
                n = int(m.group(1))
                if ip and "LOCALHOST" not in line:
                    seen[n] = kind_of(ip.group(1))
                else:
                    seen.setdefault(n, "silent")
            if seen:
                out = [seen.get(n, "silent") for n in range(1, max(seen) + 1)]
                break
    return out


def addr_of(text):
    ip, _, port = text.rpartition(":")
    return (ip, int(port))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--role", required=True, choices=["host", "join"])
    ap.add_argument("--code", default="")
    ap.add_argument("--code-file", default="")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--seconds", type=float, default=25)
    ap.add_argument("--second", type=float, default=0)
    ap.add_argument("--hold", type=float, default=0)
    ap.add_argument("--opener-ttl", type=int, default=0)
    ap.add_argument("--strict", action="store_true")
    ap.add_argument("--secret", default="")
    ap.add_argument("--dummy", default="")
    ap.add_argument("--trace", action="store_true")
    ap.add_argument("--meet", default="https://s2-meet.meeting-point.workers.dev")
    ap.add_argument("--stun", default="stun.l.google.com:19302,stun.cloudflare.com:3478,stun1.l.google.com:19302")
    ap.add_argument("--wait", type=float, default=180)
    ap.add_argument("--out", default="")
    args = ap.parse_args()
    t0 = time.monotonic()
    lines = []

    def say(text):
        line = "%7.2f  %s" % (time.monotonic() - t0, text)
        lines.append(line)
        print(line, flush=True)

    def done(code):
        if args.out:
            with open(args.out, "w", encoding="utf-8") as f:
                f.write("\n".join(lines) + "\n")
        return code

    host = args.role == "host"
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", args.port))
    sock.setblocking(False)
    second = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    second.bind(("0.0.0.0", 0))
    second.setblocking(False)
    servers = [resolve(s) for s in args.stun.split(",") if s.strip()]
    got = [a for a in stun(sock, servers) if a]
    if not got:
        say("the address servers do not answer: no test")
        return done(3)
    mine = got[0]
    say("this side from outside: %s; the outside port is %s" % (
        "one address and port for every destination" if len(set(got)) == 1 else "ANOTHER address or port for each destination (%d different of %d)" % (len(set(got)), len(got)),
        "this side's own port number" if mine[1] == sock.getsockname()[1] else "another number than this side's own"))
    if args.trace and servers and servers[0]:
        hops = trace(servers[0][0])
        say("the first hops towards the internet: %s" % (", ".join("%d %s" % (i + 1, k) for i, k in enumerate(hops)) or "no answer from any"))
    full_ttl = sock.getsockopt(socket.IPPROTO_IP, socket.IP_TTL)

    meet = args.meet.rstrip("/")
    secret = args.secret or "%032x" % random.getrandbits(128)
    code = args.code.strip().upper()
    peer = None
    if host:
        body = {"addr": "%s:%d" % mine, "secret": secret}
        if code and args.secret:
            body["code"] = code
        status, answer = post(meet + "/host", body)
        if status != 200 or "code" not in answer:
            say("the meeting point gave no code (%d)" % status)
            return done(3)
        code = answer["code"]
        if args.code_file:
            with open(args.code_file, "w") as f:
                f.write(code)
        say("the meeting point gave a code; waiting for the other side to show it")
        end = time.monotonic() + args.wait
        kept = time.monotonic()
        while peer is None and time.monotonic() < end:
            status, answer = post(meet + "/wait", {"code": code, "secret": secret})
            if status == 200 and answer.get("joiner") and not answer["joiner"].startswith("0.0.0.0"):
                peer = addr_of(answer["joiner"])
                break
            if time.monotonic() - kept > 20:      # (the outside port stays open while something goes out through it)
                kept = time.monotonic()
                stun(sock, servers[:1], 1)
            time.sleep(1.0)
        if peer is None:
            say("nobody showed the code in %.0f s" % args.wait)
            post(meet + "/stop", {"code": code, "secret": secret}, 3.0)
            return done(3)
    else:
        end = time.monotonic() + args.wait
        while args.dummy and time.monotonic() < end:      # (the code was made elsewhere: until its host is really there)
            status, answer = post(meet + "/join", {"code": code})
            if status == 200 and answer.get("host") and answer["host"] != args.dummy:
                break
            time.sleep(1.0)
        got = [a for a in stun(sock, servers) if a] or got  # (the outside port is asked for again right before it is told)
        mine = got[0]
        status, answer = post(meet + "/join", {"code": code, "addr": "%s:%d" % mine})
        if status != 200 or "host" not in answer or answer["host"] == args.dummy:
            say("the meeting point does not know the code, or its host never came (%d)" % status)
            return done(3)
        peer = addr_of(answer["host"])
    say("the other side is known (its outside port is %s); both send now" % ("the game's own number" if peer[1] == 27025 else "another number than the game's"))

    # ---- both send, and count
    start = time.monotonic()
    seq = 0
    sent = sent2 = openers = 0
    here = {"exact": 0, "other_port": 0, "elsewhere": 0}        # what arrived on the main socket, by where it came from
    here2 = {"exact": 0, "other_port": 0, "elsewhere": 0}       # ... on the second socket
    openers_here = 0                                            # the other side's short-lived packets that arrived all the same
    first = {}
    there = None      # the other side's newest account of what it received
    last_send = 0.0
    heard = None
    full_since = None
    if args.hold:
        say("this side holds for %.0f s%s%s" % (args.hold, (", sending packets that live for %d hops" % args.opener_ttl) if args.opener_ttl else ", sending nothing",
                                              "" if args.strict else ", or until the other side is heard"))
    while time.monotonic() - start < args.seconds:
        now = time.monotonic()
        holding = now - start < args.hold and (args.strict or heard is None)
        if now - last_send >= 0.05:
            last_send = now
            seq += 1
            body = MARK + bytes([1 if host else 2, 2 if holding else 0]) + struct.pack("<IIIII", seq, here["exact"], here["other_port"], here["elsewhere"], sum(here2.values()))
            try:
                if holding:
                    if args.opener_ttl:
                        sock.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, args.opener_ttl)
                        sock.sendto(body, peer)
                        sock.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, full_ttl)
                        openers += 1
                else:
                    if full_since is None:
                        full_since = now - start
                        say("this side's first packet that can travel all the way leaves %.2f s after both began%s" % (full_since, "" if heard is None or not args.hold else " (the other side was heard)"))
                    sock.sendto(body, peer)
                    sent += 1
            except OSError:
                pass
            if args.second and now - start >= args.second:
                body2 = MARK + bytes([1 if host else 2, 1]) + body[6:]
                try:
                    second.sendto(body2, peer)
                    sent2 += 1
                except OSError:
                    pass
        r, _, _ = select.select([sock, second], [], [], 0.01)
        for s in r:
            for _ in range(64):
                try:
                    data, src = s.recvfrom(2048)
                except OSError:
                    break
                if len(data) < 26 or data[0:4] != MARK or data[4] == (1 if host else 2):
                    continue
                count = here if s is sock else here2
                where = "exact" if src == peer else "other_port" if src[0] == peer[0] else "elsewhere"
                count[where] += 1
                if data[5] == 2:
                    openers_here += 1
                if heard is None:
                    heard = now - start
                if (s is sock, where, data[5]) not in first:
                    first[(s is sock, where, data[5])] = now - start
                    say("the first %s from the other side's %s socket arrives on this side's %s socket, %s, %.2f s after both began" % (
                        "SHORT-LIVED packet" if data[5] == 2 else "packet", "second" if data[5] == 1 else "main", "main" if s is sock else "second",
                        {"exact": "from the place the meeting point named", "other_port": "from the named address but ANOTHER PORT", "elsewhere": "from ANOTHER ADDRESS"}[where], now - start))
                there = struct.unpack_from("<IIII", data, 10)
    again = [a for a in stun(sock, servers) if a]
    say("this side from outside afterwards: %s" % ("no answer" if not again else "as before" if again[0] == mine else "CHANGED (%s address, %s port)" % ("another" if again[0][0] != mine[0] else "the same", "another" if again[0][1] != mine[1] else "the same")))
    if host:
        post(meet + "/stop", {"code": code, "secret": secret}, 3.0)
    else:
        post(meet + "/join", {"code": code, "addr": "0.0.0.0:0"}, 3.0)
    say("sent %d packets from the main socket%s%s" % (sent, (" and %d from the second" % sent2) if sent2 else "", (", and %d short-lived ones before" % openers) if openers else ""))
    if openers_here:
        say("%d of the other side's short-lived packets arrived here: they lived longer than they should" % openers_here)
    say("arrived here on the main socket: %d from the named place, %d from the named address but another port, %d from another address" % (here["exact"], here["other_port"], here["elsewhere"]))
    say("arrived here on the second socket (which the other side was never told of): %d" % sum(here2.values()))
    if there is None:
        say("the other side's account never arrived")
    else:
        say("the other side says it received on its main socket: %d from the named place, %d from another port of it, %d from another address; %d on its second socket" % there)
    to_here = sum(here.values()) + sum(here2.values()) > 0
    to_there = there is not None and sum(there) > 0
    say("RESULT: to this side %s, to the other side %s" % ("packets arrive" if to_here else "NOTHING arrives", "packets arrive" if to_there else ("NOTHING arrives" if there is not None or not to_here else "not known")))
    return done(0 if to_here and to_there else 2)


if __name__ == "__main__":
    sys.exit(main())
