"""Test: the meeting point on this PC. It answers as meeting-point\\worker.js does (the same four calls, the same
answers and limits), with its memory in place of the database, so that tests of online play need nothing outside
the PC and nothing of a test is left with the real one.

    python meetlocal.py --port 8777 --code WOLF-4271 --log runs\\x\\meet.txt
    S2_MEET_URL=http://127.0.0.1:8777/from/127.0.10.1     (the game's setting, see src\\game\\meet.cpp)

The real service knows a caller's public address from the connection itself. Here every call comes from this PC, so
a game says who it is in its address: "/from/<address>" before the call's own path.

  --code <code>     the first code handed out (so that a test knows it beforehand); later ones are drawn
  --forget <s>      the first code is forgotten so many seconds after it was made (a code that ran out)
  --host-seconds, --join-seconds   how long a host's entry and a friend's entry are kept (900, 120)
  --slow <ms>       every answer waits so long
  --late <s>        a friend's address is named to the host only so long after it was first left (a host whose
                    question comes late: it asks every fifteen seconds when nobody has come for a long time)
  --down <s>,<s>    between those seconds after the start nothing is answered (the connection is taken and dropped)
"""
import argparse
import queue
import json
import random
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

WORDS = ("WOLF BEAR HAWK LION DEER CROW DOVE FROG GOAT LAMB MOLE MOTH NEWT PUMA SEAL SWAN TOAD WASP WREN LYNX "
         "BOAT SHIP SAIL DOCK PIER REEF TIDE WAVE SAND DUNE HILL PEAK CAVE LAKE POND RAIN SNOW WIND MIST STAR MOON "
         "FIRE IRON GOLD SALT ROPE NAIL BOLT GEAR LAMP BELL DRUM HARP HORN KITE COIN RING GATE WALL ROOF DOOR PATH ROAD "
         "BARN MILL FARM TOWN PARK YARD TREE LEAF ROOT SEED MOSS FERN PINE PALM ROSE CORN RICE BEAN PLUM PEAR LIME KIWI "
         "CAKE MILK SOUP TACO BLUE GRAY PINK RUBY JADE OPAL ONYX EAST WEST").split()
ADDR = re.compile(r"^\d{1,3}(\.\d{1,3}){3}:\d{1,5}$")
CODE = re.compile(r"^[A-Z]{4}-\d{4}$")
SECRET = re.compile(r"^[0-9a-f]{16,64}$")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8777)
    ap.add_argument("--code", default="")
    ap.add_argument("--forget", type=float, default=0)
    ap.add_argument("--host-seconds", type=float, default=900)
    ap.add_argument("--join-seconds", type=float, default=120)
    ap.add_argument("--slow", type=float, default=0)
    ap.add_argument("--late", type=float, default=0)
    ap.add_argument("--down", default="")
    ap.add_argument("--log", default="")
    args = ap.parse_args()

    start = time.monotonic()
    out = open(args.log, "w", buffering=1) if args.log else sys.stdout
    lock = threading.Lock()
    hosts, joins = {}, {}
    first = {"code": args.code, "made": None}
    down = [float(x) for x in args.down.split(",")] if args.down else None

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

    def handle(path, b, came):
        now = time.monotonic()
        if first["made"] is not None and args.forget and now - first["made"] >= args.forget and args.code in hosts:
            del hosts[args.code]
            joins.pop(args.code, None)
            log("the code %s is forgotten (--forget)" % args.code)
        if path == "/host":
            if not ADDR.match(str(b.get("addr", ""))) or not SECRET.match(str(b.get("secret", ""))) or ("lan" in b and not ADDR.match(str(b["lan"]))):
                return 400, {"error": "fields"}
            code = b.get("code")
            if isinstance(code, str) and CODE.match(code) and code in hosts and hosts[code]["secret"] == b["secret"]:
                hosts[code].update(addr=b["addr"], seen=now, lan=b.get("lan"), ip=came)
                return 200, {"code": code}
            for c in [c for c, h in hosts.items() if now - h["seen"] > args.host_seconds]:
                del hosts[c]
            for c in [c for c, j in joins.items() if now - j["seen"] > args.join_seconds]:
                del joins[c]
            for _ in range(12):
                code = first["code"] or "%s-%04d" % (random.choice(WORDS), random.randrange(10000))
                if first["code"]:
                    first["code"], first["made"] = "", now
                if code not in hosts:
                    hosts[code] = dict(addr=b["addr"], secret=b["secret"], seen=now, lan=b.get("lan"), ip=came)
                    return 200, {"code": code}
            return 503, {"error": "busy"}
        if path == "/wait":
            if not CODE.match(str(b.get("code", ""))) or not SECRET.match(str(b.get("secret", ""))):
                return 400, {"error": "fields"}
            h = hosts.get(b["code"])
            if not h or h["secret"] != b["secret"]:
                return 404, {"error": "not_found"}
            j = joins.get(b["code"])
            if j and args.late and now - j["first"] < args.late:
                j = None
            elif j and args.late and not j.get("named"):
                j["named"] = True
                log("the friend's address is named to the host %.1f s after it was left (--late)" % (now - j["first"]))
            return 200, {"joiner": j["addr"] if j and now - j["seen"] <= args.join_seconds else None}
        if path == "/join":
            if not CODE.match(str(b.get("code", ""))) or ("addr" in b and not ADDR.match(str(b["addr"]))):
                return 400, {"error": "fields"}
            h = hosts.get(b["code"])
            if not h or now - h["seen"] > args.host_seconds:
                return 404, {"error": "not_found"}
            if "addr" in b:
                was = joins.get(b["code"])
                same = was and was["addr"] == b["addr"] and now - was["seen"] <= args.join_seconds
                joins[b["code"]] = dict(addr=b["addr"], seen=now, first=was["first"] if same else now, named=bool(same and was.get("named")))
            near = h["lan"] and h["ip"] and h["ip"] == came
            return 200, ({"host": h["addr"], "lan": h["lan"]} if near else {"host": h["addr"]})
        if path == "/stop":
            if not CODE.match(str(b.get("code", ""))) or not SECRET.match(str(b.get("secret", ""))):
                return 400, {"error": "fields"}
            h = hosts.get(b["code"])
            if h and h["secret"] == b["secret"]:
                del hosts[b["code"]]
                joins.pop(b["code"], None)
            return 200, {"ok": True}
        return 404, {"error": "path"}

    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a):
            pass

        def reply(self, status, o):
            body = json.dumps(o).encode()
            self.send_response(status)
            self.send_header("content-type", "application/json")
            self.send_header("cache-control", "no-store")
            self.send_header("content-length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def split(self):
            path, came = self.path, self.client_address[0]
            m = re.match(r"^/from/([0-9.]+)(/.*)?$", path)
            if m:
                came, path = m.group(1), m.group(2) or "/"
            return path, came

        def do_GET(self):
            path, _ = self.split()
            if path == "/":
                return self.reply(200, {"ok": True, "what": "co-op meeting point (a test's own)", "version": 1})
            self.reply(405, {"error": "method"})

        def do_POST(self):
            path, came = self.split()
            n = int(self.headers.get("content-length") or 0)
            text = self.rfile.read(n).decode("utf-8", "replace") if n else ""
            t = time.monotonic() - start
            if down and down[0] <= t < down[1]:
                log("%s from %s: not answered (--down)" % (path, came))
                self.close_connection = True
                self.connection.close()
                return
            if args.slow:
                time.sleep(args.slow / 1000)
            if len(text) > 400:
                return self.reply(400, {"error": "too_long"})
            try:
                b = json.loads(text)
                assert isinstance(b, dict)
            except Exception:
                return self.reply(400, {"error": "body"})
            with lock:
                status, o = handle(path, b, came)
            shown = {k: (v if k != "secret" else "...") for k, v in b.items()}
            log("%s from %s %s -> %d %s" % (path, came, json.dumps(shown), status, json.dumps(o)))
            self.reply(status, o)

    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    server.daemon_threads = True
    log("the meeting point of this test listens on 127.0.0.1:%d%s" % (args.port, (", first code " + args.code) if args.code else ""))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
