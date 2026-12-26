#!/bin/sh
# Test: one hidden game on the real network (the build tree's own game, which Windows' firewall knows). It hosts
# from its main menu: the real address servers tell it its port from outside, the real meeting point gives it an
# invite code, and its script goes down the rows of the Display and Co-op page (scripts/online/menu_tour.txt;
# pictures at the rows in runs/NAME). Meanwhile tools/knock.py knocks at it from this PC's own network address:
# without a code, and with the game's code. Nothing leaves the PC but the game's own questions to the address
# servers and the meeting point, which are the ones every hosting game asks.
# The run's log and pictures show this PC's invite code and half of its internet address: they stay on this PC.
#   sh tools/realnet.sh NAME ["NAME=value;..."]
cd "$(dirname "$0")/.."
N=${1:-realnet}
if grep -v "[\\\\#]" out/hold_while.txt 2>/dev/null | tr -d "\r" | while read -r g; do [ -n "$g" ] && tasklist | grep -iF "$g"; done | grep -q .; then echo "nothing is run: a program of out/hold_while.txt runs"; exit 0; fi
(timeout 170 powershell -NoProfile -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds 64 -Name $N -Script scripts/online/menu_tour.txt -Priority Normal -Tail 0 \
  -Width 1280 -Height 720 -More "coop = 2" -Vars "S2_TEST_NAME=HOSTPC;S2_MENU_TRACE=1;S2_TEST_SCRIPT_WAITS=1;S2_TEST_MARK_AT=33,35.5,39.5,50.5,52,60.5;$2" > runs/$N.out 2>&1) &
sleep 18
python - <<'PY'
import glob, os, re, socket, subprocess, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
try:
    s.connect(("192.0.2.1", 9)); mine = s.getsockname()[0]
except OSError:
    mine = ""
s.close()
logs = sorted(glob.glob("out/build/release/logs/*.log"), key=os.path.getmtime)
code = ""
for _ in range(20):
    text = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
    m = re.findall(r"meet: this game's invite code is (\S+)", text)
    if m:
        code = m[-1]; break
    time.sleep(1)
kind = "a home network's" if re.match(r"(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.|169\.254\.)", mine) else "the range providers share out (100.64 to 100.127)" if re.match(r"100\.(6[4-9]|[7-9]\d|1[01]\d|12[0-7])\.", mine) else "another kind"
print("this PC's own network address is of %s; the game has %s" % (kind, "an invite code from the meeting point" if code else "NO invite code"))
def knock(more, label):
    out = subprocess.run([sys.executable, "tools/knock.py", "--to", mine + ":27025", "--bind", mine] + more, capture_output=True, text=True).stdout.strip()
    print("-- %s\n%s" % (label, re.sub(r"the code \S+", "the game's code", out)))
if mine:
    knock([], "no code, from this PC's own network address")
    if code: knock(["--code", code], "the game's code, from there")
PY
wait
grep "exited\|nothing is run\|refus\|stopped after" runs/$N.out
p=$(grep -h "pictures to" "runs/$N/log.txt" | sed 's/.*pictures to \([a-z0-9_]*\) .*/\1/')
cp out/build/release/logs/"$p"/mark_*.jpg "runs/$N/" 2>/dev/null
grep -h "net: internet:\|meet: this game's invite code\|net: a game calls\|menu: the page's words are drawn" "runs/$N/log.txt" | sed 's/^\[ *\([0-9.]*\)\] \[[a-z]*\] \[[a-z0-9]*\] /  \1 /' \
  | sed 's/invite code is [A-Z]*-[0-9]*/invite code is (a code)/; s/from [0-9.x]*:[0-9]*/from (an address)/' | cut -c1-260
grep -c "exception\|EXCEPTION" "runs/$N/log.txt"
