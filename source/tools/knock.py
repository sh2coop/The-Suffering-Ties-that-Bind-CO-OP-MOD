"""Test: a game that asks to be let in, without the game. It sends the knocks of src\\game\\net.cpp (type 15) to a
hosting game and prints what comes back: a ring (type 16: let in, or somebody is in already) or a refusal (type 13).

    python knock.py --to 127.0.0.1:27025                      a typed address (key 0)
    python knock.py --to 127.0.0.2:27025 --code WOLF-4271     with an invite code
    python knock.py --to ... --code BEAR-0001 --wrong 25      25 different wrong codes, then the one given
    python knock.py --to ... --protocol 2                     as a game of another version
  --bind <address>   the address the knocks come from (127.0.0.9)
"""
import argparse
import socket
import struct
import time

WHY = {1: "another version of the link", 2: "somebody is in already", 3: "that game does not host", 4: "the code is not that game's"}


def key_of(code):
    h = 1469598103934665603
    for c in ("S2 invite " + code).encode():
        h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h or 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--to", required=True)
    ap.add_argument("--bind", default="127.0.0.9")
    ap.add_argument("--code", default="")
    ap.add_argument("--protocol", type=int, default=3)
    ap.add_argument("--session", type=int, default=0x1234ABCD)
    ap.add_argument("--count", type=int, default=3)
    ap.add_argument("--wrong", type=int, default=0)
    args = ap.parse_args()
    ip, port = args.to.rsplit(":", 1)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((args.bind, 0))
    s.settimeout(0.3)

    def knock(key, label):
        got = []
        for _ in range(args.count):
            s.sendto(b"S2T1" + bytes([15, args.protocol, 0, 0]) + struct.pack("<QII", key, args.session, 0x51515151), (ip, int(port)))
            try:
                d, frm = s.recvfrom(2048)
            except (socket.timeout, ConnectionResetError):
                continue
            if d[:4] != b"S2T1":
                continue
            if d[4] == 16 and len(d) >= 48:
                flags = d[6]
                got.append("a ring: %s%s%s, from the game of %s" % ("the answer to the knock" if flags & 1 else "a call", ", somebody is in already" if flags & 2 else "", ", a level is in play" if flags & 4 else "",
                                                                  d[24:44].split(b"\0")[0].decode("ascii", "replace")))
            elif d[4] == 13 and len(d) >= 7:
                got.append("refused: " + WHY.get(d[5], str(d[5])))
            else:
                got.append("a packet of type %d" % d[4])
            break
        print("%s: %s" % (label, got[0] if got else "nothing comes back"))
        return bool(got)

    for i in range(args.wrong):
        answered = knock(key_of("ZZZZ-%04d" % i), "wrong code %d" % (i + 1))
        time.sleep(0.55 if answered else 0.05)   # (the game refuses twice a second at most)
    knock(key_of(args.code) if args.code else 0, "the code " + args.code if args.code else "no code (a typed address)")


if __name__ == "__main__":
    main()
