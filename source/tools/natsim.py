"""Test: the internet between two copies of the game on one PC. Two home routers and the address servers.

Two PCs behind home routers reach each other by sending to each other at the same moment (src\\game\\net.cpp, the
knocks and rings). One PC cannot show that over the real internet: its own router (or its provider's) does not turn
a packet round that is meant for its own outside address. So this program is the internet for a test: every address
that is "outside" belongs to it, on the PC's loopback network, and it does to each packet what a home router would.

    the host's game    127.0.0.2 (S2_COOP_BIND)   behind router A, which is 127.0.10.1 from outside
    the friend's game  127.0.0.3                  behind router B, which is 127.0.10.2 from outside
    address servers    127.0.9.1:3478, 127.0.9.2:3478, 127.0.9.3:3478  (S2_STUN)

A game sends to an outside address; the packet arrives here, on the socket that is that address. Its sender's router
gives it an outside port (a socket of this program at that port), the receiving router decides whether it is let in,
and if so it is handed to the game behind it, from the sender's outside address: exactly what the game would see.

A real router gives a packet its outside port whether or not anything is open where the packet is going, and what
it has given out decides what it gives out next and whom it lets in. So this program has to see packets for outside
ports that do not exist yet as well: every router owns a fixed set of port numbers at its outside address, all of
them open sockets here from the start: the game's own port and the fifteen after it, and sixty-four from 41000
(router A) or 52000 (router B), which is where "moved", "sequential" and "random" take theirs from. A packet for a
port that is not given out is counted and dropped, after its sender's router has done its part.

    python natsim.py --a one,port --b sequential,port --log runs\\x\\natsim.txt

A router is "<ports>,<lets in>[,option...]":
  ports     one         one outside port for every destination, the game's own port number if it is free
            moved       one outside port for every destination, another number than the game's
            sequential  another outside port for each destination, counting up (many provider-side routers)
            random      another outside port for each destination, anywhere
            blocked     nothing gets out at all (no internet, or a firewall)
  lets in   open        anybody may send to an outside port once it exists
            address     only addresses the game has sent to through that port
            port        only the very address and port the game has sent to (most home routers)
  options   timeout=<s>      an outside port is forgotten after so long without a packet out (120)
            rebind=<s>       so long after the two games first reached each other, the router forgets every outside
                             port and gives out others (it was restarted, or the provider moved it)
            rebind_wait=<s>  the same, counted from the router's first answer from an address server
            newip=<address>  ... and it has this outside address from then on
            skip=<n>         a counting router: something else on its network takes n ports between the address
                             servers' answers and the game's first packet to anybody else
            busy=<n>         a counting router: something else on its network takes n ports each time the game calls
                             from another port of its own
            hairpin          a packet for the router's own outside address is turned round (most do not)
            same             router B only: there is no router B, the friend's game is behind router A too (one home)
            poison           the router remembers a packet it did not let in for 30 s (a new one from there makes it
                             30 s again); when the game behind it then sends to where that packet came from, this one
                             conversation gets another outside port than the game's usual one. (The owner's provider,
                             measured on 2026-12-23; routers built on Linux's connection tracking do this when their
                             own firewall lets such a packet through to themselves.) Only for "one" and "moved".
            hops=<n>         the router is the n-th hop from the game (1: a home router; 2 or more: a provider's
                             router behind others). A knock with a life in hops (its byte 7, an opening packet,
                             src\\game\\net.cpp) opens the router only if it lives for n + 1 hops or more, and goes no
                             further unless it lives long enough to reach the other router: n + --middle hops.

--middle <n>: the hops between the two routers (8).

--lane <n>: a second test at the same time has its own internet: every address above with <n> as its second number
(the host's game 127.<n>.0.2, router A 127.<n>.10.1, the address servers 127.<n>.9.1 and so on).
"""
import argparse
import queue
import threading
import random
import select
import socket
import struct
import sys
import time

STUN = [("127.0.9.1", 3478), ("127.0.9.2", 3478), ("127.0.9.3", 3478)]
POOL = 64   # outside ports a router takes "moved", "sequential" and "random" ports from


class Mapping:
    def __init__(self, router, inside, key, sock, ip, port, now):
        self.router, self.inside, self.key, self.sock, self.ip, self.port = router, inside, key, sock, ip, port
        self.dests = {}          # (ip, port) the game has sent to through this port -> when last
        self.last_out = now
        self.let_in = 0


def new_socket():
    """a UDP socket with room for a large picture's packets: Windows' own 64 kB overflow while this program waits for
    the processor, and the game would be blamed for what the test lost (seventeen pictures of 1440p at 100 a second
    within a moment, 2026-12-23)"""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4 << 20)
    return s


class Router:
    def __init__(self, name, inside_ip, public_ip, spec, log):
        parts = [p.strip() for p in spec.split(",") if p.strip()]
        self.name, self.inside_ip, self.public_ip, self.log = name, inside_ip, public_ip, log
        self.ports = parts[0] if parts else "one"
        self.lets_in = parts[1] if len(parts) > 1 and "=" not in parts[1] and parts[1] in ("open", "address", "port") else "port"
        opts = dict(p.split("=", 1) for p in parts[1:] if "=" in p)
        flags = {p for p in parts[1:] if "=" not in p}
        self.timeout = float(opts.get("timeout", 120))
        self.rebind = float(opts["rebind"]) if "rebind" in opts else None
        self.rebind_wait = float(opts["rebind_wait"]) if "rebind_wait" in opts else None
        self.newip = opts.get("newip")
        self.hairpin = "hairpin" in flags
        self.poison = "poison" in flags
        self.hops = int(opts.get("hops", 1))
        self.poisoned = {}       # ((address, port) a packet that was not let in came from, the outside port it was for) -> when last
        self.skip = int(opts.get("skip", 0))
        self.busy = int(opts.get("busy", 0))
        self.inside_seen = set()
        self.base = int(opts.get("base", 41000 if name == "A" else 52000))
        self.next_port = self.base
        self.maps = {}
        self.changes = 0         # (counts every change of the router's sockets: the main loop's lists are made again then)
        self.rebound = False
        self.first_stun = None
        assert self.ports in ("one", "moved", "sequential", "random", "blocked"), spec
        # every outside port this router can ever have, open from the start: (address, port) -> socket
        self.spare = {}
        for ip in [public_ip] + ([self.newip] if self.newip else []):
            for port in list(range(27025, 27025 + 16)) + list(range(self.base, self.base + POOL)):
                s = new_socket()
                s.bind((ip, port))
                s.setblocking(False)
                self.spare[(ip, port)] = s

    def key(self, src, dest):
        return src if self.ports in ("one", "moved") else (src, dest)

    def bind(self, want):
        """a socket at one of the router's outside ports: the wanted number, or the next free one of its kind"""
        for attempt in range(400):
            port = want if attempt == 0 and want else None
            if port is None:
                if self.ports == "random" or (self.ports in ("one", "moved") and self.rebound):
                    port = self.base + random.randrange(POOL)
                else:
                    port = self.base + (self.next_port - self.base) % POOL
                    self.next_port += 1
            s = self.spare.pop((self.public_ip, port), None)
            self.changes += 1
            if s is not None:
                return s, port, True
            if attempt == 0 and want:   # (a game's port outside the set: a socket of its own)
                s = new_socket()
                try:
                    s.bind((self.public_ip, port))
                except OSError:
                    s.close()
                    continue
                s.setblocking(False)
                # (the ports after it are the router's too: a packet for one of them is seen, and a router that
                # remembers keeps it in mind, as for any port of its own. The host's game tries the six ports
                # after the one it was told.)
                for d in range(1, 9):
                    if (self.public_ip, port + d) in self.spare or port + d > 65535:
                        continue
                    n = new_socket()
                    try:
                        n.bind((self.public_ip, port + d))
                    except OSError:
                        n.close()
                        continue
                    n.setblocking(False)
                    self.spare[(self.public_ip, port + d)] = n
                return s, port, False
        raise RuntimeError("no free port for router " + self.name)

    def remember(self, seen, port, now):
        """a packet from `seen` for the outside port `port` was not let in: a router of the kind "poison" keeps that in mind"""
        if not self.poison or self.ports not in ("one", "moved"):
            return
        if (seen, port) not in self.poisoned:
            self.log("%s: remembers the packet it did not let in, from %s:%d for its outside port %d" % (self.name, seen[0], seen[1], port))
        self.poisoned[(seen, port)] = now

    def out(self, src, dest, now):
        """the outside port a packet from the game at src to dest leaves through (made if there is none)"""
        k = self.key(src, dest)
        m = self.maps.get(k)
        if m and now - m.last_out > self.timeout:
            self.log("%s: outside port %d is forgotten (nothing went out through it for %.0f s)" % (self.name, m.port, self.timeout))
            self.forget(m)
            m = None
        if self.poison and self.ports in ("one", "moved") and dest not in STUN:
            # a conversation of its own, on another outside port: one that began while the router remembered a packet
            # from there that it had not let in
            k2 = ("apart", src, dest)
            m2 = self.maps.get(k2)
            if m2 and now - m2.last_out > 30:
                self.log("%s: the conversation of its own with %s:%d on outside port %d is forgotten" % (self.name, dest[0], dest[1], m2.port))
                self.forget(m2)
                m2 = None
            if m2:
                m2.dests[dest] = now
                m2.last_out = now
                return m2
            usual = m.port if m else (src[1] if self.ports == "one" and not self.rebound else None)
            going = m is not None and dest in m.dests and now - m.dests[dest] <= self.timeout
            when = self.poisoned.get((dest, usual)) if usual is not None else None
            if when is not None and now - when > 30:
                del self.poisoned[(dest, usual)]
                when = None
            if when is not None and not going:
                s, port, pooled = self.bind(0)
                m2 = Mapping(self, src, k2, s, self.public_ip, port, now)
                m2.pooled = pooled
                self.maps[k2] = m2
                m2.dests[dest] = now
                self.log("%s: %s:%d to %s:%d leaves as port %d and not %d: a packet from there came %.1f s ago, before the game had sent to it" % (
                    self.name, src[0], src[1], dest[0], dest[1], port, usual, now - when))
                return m2
        if not m:
            if self.skip and dest not in STUN:
                self.log("%s: %d ports go to something else on the network first" % (self.name, self.skip))
                self.next_port += self.skip
                self.skip = 0
            if self.busy and src not in self.inside_seen:
                if self.inside_seen:
                    self.log("%s: %d ports went to something else on the network meanwhile" % (self.name, self.busy))
                    self.next_port += self.busy
                self.inside_seen.add(src)
            keep = src[1] if self.ports == "one" and not self.rebound else 0
            s, port, pooled = self.bind(keep)
            m = Mapping(self, src, k, s, self.public_ip, port, now)
            m.pooled = pooled
            self.maps[k] = m
            self.log("%s: %s:%d to %s:%d leaves as %s:%d" % (self.name, src[0], src[1], dest[0], dest[1], m.ip, m.port))
        m.dests[dest] = now
        m.last_out = now
        return m

    def forget(self, m):
        self.changes += 1
        if m.pooled:
            self.spare[(m.ip, m.port)] = m.sock   # (the port is the router's still, only given out to nobody)
        else:
            m.sock.close()
        self.maps.pop(m.key, None)

    def accepts(self, m, seen_from, now):
        """is a packet that shows this outside address let in through the outside port m?"""
        if now - m.last_out > self.timeout:
            return False
        live = [d for d, t in m.dests.items() if now - t <= self.timeout]
        if self.lets_in == "open":
            return True
        if self.lets_in == "address":
            return any(d[0] == seen_from[0] for d in live)
        return seen_from in live

    def restart(self):
        self.log("%s: the router forgets its %d outside ports%s" % (self.name, len(self.maps), (" and is %s from now on" % self.newip) if self.newip else ""))
        for m in list(self.maps.values()):
            self.forget(m)
        self.rebound = True
        if self.newip:
            self.public_ip = self.newip


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a", default="one,port")
    ap.add_argument("--b", default="one,port")
    ap.add_argument("--log", default="")
    ap.add_argument("--seconds", type=float, default=0)
    ap.add_argument("--lane", type=int, default=0)
    ap.add_argument("--middle", type=int, default=8)
    args = ap.parse_args()
    global STUN
    lane = "127.%d." % args.lane
    STUN = [(lane + "9.1", 3478), (lane + "9.2", 3478), (lane + "9.3", 3478)]

    start = time.monotonic()
    out = open(args.log, "w", buffering=1) if args.log else sys.stdout

    # (The lines are written by a thread of their own: this PC's disks stand still for a second now and then, and a
    # line that waited for them held every packet up meanwhile. Seen 2026-12-23: a second without anything between
    # two test games, and a hundred pictures lost, exactly where a line was written.)
    lines = queue.Queue()

    def writer():
        while True:
            text = lines.get()
            out.write(text)
            out.flush()
            lines.task_done()

    threading.Thread(target=writer, daemon=True).start()

    def log(text):
        lines.put("%8.3f  %s\n" % (time.monotonic() - start, text))

    a = Router("A", lane + "0.2", lane + "10.1", args.a, log)
    same = "same" in [p.strip() for p in args.b.split(",")]
    b = a if same else Router("B", lane + "0.3", lane + "10.2", args.b, log)
    routers = {lane + "0.2": a, lane + "0.3": b}
    def words(r):
        return "%s, lets in: %s%s%s%s" % (r.ports, r.lets_in, ", turns packets for itself round" if r.hairpin else "",
                                          ", remembers packets it did not let in" if r.poison else "", (", hop %d from its game" % r.hops) if r.hops != 1 else "")
    log("router A: " + words(a))
    log("router B: the friend's game is behind router A too" if same else "router B: " + words(b))

    stun = []
    for addr in STUN:
        s = new_socket()
        s.bind(addr)
        s.setblocking(False)
        stun.append(s)
    stun_addr = {s: addr for s, addr in zip(stun, STUN)}

    counts = {}
    said = {}

    def count(what, detail=None):
        counts[what] = counts.get(what, 0) + 1
        if detail and said.get(what, 0) < 4:   # (the first few of each kind in full)
            said[what] = said.get(what, 0) + 1
            log("%s: %s" % (what, detail))

    linked = None       # when a packet first got from one game to the other
    built = None        # what the lists of sockets below were made for
    socks, owner, closed = [], {}, {}
    last_counts = (0, None)

    while True:
        now = time.monotonic()
        if args.seconds and now - start > args.seconds:
            break
        # the routers' own events
        for r in {a, b}:
            if r.rebind is not None and linked is not None and now - linked >= r.rebind:
                r.rebind = None
                r.restart()
            if r.rebind_wait is not None and r.first_stun is not None and now - r.first_stun >= r.rebind_wait:
                r.rebind_wait = None
                r.restart()
        if now - last_counts[0] >= 5 and counts and counts != last_counts[1]:
            last_counts = (now, dict(counts))
            log("so far: " + ", ".join("%s %d" % kv for kv in sorted(counts.items())))

        if built != (a.changes, b.changes, len(a.maps), len(b.maps)):
            built = (a.changes, b.changes, len(a.maps), len(b.maps))
            socks = list(stun)
            owner = {}
            closed = {}     # a socket at an outside port that is given out to nobody -> (its router, address, port)
            for r in {a, b}:
                for m in r.maps.values():
                    socks.append(m.sock)
                    owner[m.sock] = m
                for (ip, port), s in r.spare.items():
                    socks.append(s)
                    closed[s] = (r, ip, port)
        try:
            ready, _, _ = select.select(socks, [], [], 0.05)
        except (OSError, ValueError):
            continue
        for s in ready:
            for _ in range(64):
                try:
                    data, src = s.recvfrom(4096)
                except (BlockingIOError, ConnectionResetError):
                    break
                except OSError:
                    break
                now = time.monotonic()
                r = routers.get(src[0])
                if r is None:
                    count("a packet from an address that is no game's", "%s:%d" % src)
                    continue
                if r.ports == "blocked":
                    count("%s: nothing gets out" % r.name)
                    continue
                if s in stun_addr:   # an address server: it answers with the address it saw the question come from
                    dest = stun_addr[s]
                    if len(data) < 20 or data[0:2] != b"\x00\x01" or data[4:8] != b"\x21\x12\xa4\x42":
                        count("an address server got something that is no question")
                        continue
                    m = r.out(src, dest, now)
                    if r.first_stun is None:
                        r.first_stun = now
                    ip = struct.unpack("!I", socket.inet_aton(m.ip))[0] ^ 0x2112A442
                    answer = b"\x01\x01\x00\x0c" + data[4:20] + struct.pack("!HHBBHI", 0x0020, 8, 0, 1, m.port ^ 0x2112, ip)
                    s.sendto(answer, src)
                    count("%s: address server answers" % r.name)
                    continue
                target = owner.get(s)
                if target is None and s not in closed:
                    continue
                # An opening packet: a knock with a life in hops (src\game\net.cpp). Too few to get through its own
                # router: it was never there. Enough for that and too few for the other router: its own router has
                # given it a port and lets answers in, and it ends on the way. More: a packet like any other.
                life = data[7] if len(data) >= 8 and data[0:4] == b"S2T1" and data[4] == 15 else 0
                if life:
                    where = (target.ip, target.port) if target is not None else closed[s][1:]
                    if life < r.hops + 1:
                        count("%s: an opening packet ends before it is through the router" % r.name, "a life of %d hops, the router is hop %d" % (life, r.hops))
                        continue
                    if life < r.hops + args.middle:
                        r.out(src, where, now)
                        count("%s: an opening packet opens the router and ends on the way" % r.name, "%s:%d to %s:%d, a life of %d hops" % (src[0], src[1], where[0], where[1], life))
                        continue
                    count("%s: an opening packet lives long enough to arrive" % r.name, "a life of %d hops, the other router is hop %d" % (life, r.hops + args.middle))
                if target is None:
                    # an outside port that is given out to nobody: the sender's router gives the packet its
                    # port all the same, and the packet goes no further
                    r2, ip, port = closed[s]
                    m = r.out(src, (ip, port), now)
                    r2.remember((m.ip, m.port), port, now)
                    count("%s: nothing is behind that outside port" % r2.name, "%s:%d to %s:%d" % (src[0], src[1], ip, port))
                    continue
                if target.sock.fileno() == -1:
                    continue
                dest = (target.ip, target.port)
                r2 = target.router
                if r2 is r and not r.hairpin:
                    r.out(src, dest, now)   # (the port is made all the same: the packet did leave the game)
                    count("%s: a packet for the router's own outside address is not turned round" % r.name, "%s:%d to %s:%d" % (src[0], src[1], dest[0], dest[1]))
                    continue
                m = r.out(src, dest, now)
                seen = (m.ip, m.port)
                if not r2.accepts(target, seen, now):
                    r2.remember(seen, target.port, now)
                    count("%s: not let in" % r2.name, "from %s:%d to the outside port %d (%s)" % (seen[0], seen[1], target.port, "the game there has not sent to that address" + (" and port" if r2.lets_in == "port" else "")))
                    continue
                try:
                    m.sock.sendto(data, target.inside)
                except OSError:
                    continue
                target.let_in += 1
                way = "%s to %s" % (r.name, r2.name) if r is not r2 else "%s to itself" % r.name
                if counts.get(way, 0) == 0:
                    log("%s: the first packet gets through, %s:%d to the outside port %d, the game at %s:%d sees it come from %s:%d" % (way, src[0], src[1], target.port, target.inside[0], target.inside[1], seen[0], seen[1]))
                count(way)
                if linked is None and counts.get("A to B", 0) and counts.get("B to A", 0):
                    linked = now
                    log("the two games have reached each other both ways")
    log("end: " + ", ".join("%s %d" % kv for kv in sorted(counts.items())))
    lines.join()


if __name__ == "__main__":
    main()
