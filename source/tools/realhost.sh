#!/bin/sh
# Test: a real connection between two networks. One hidden game on this PC hosts in a level on the real network (the
# build tree's own game, which Windows' firewall knows; the real address servers and the real meeting point, as
# tools/realnet.sh). When it has its invite code, a stand-in for the friend's game (tools/robotfriend.py) is started
# on a hosted runner somewhere else on the internet: the workflow "friend" of a private repository that holds that one
# program (REPO, "owner/name"), which gets the code and joins as a friend's game would: through the meeting point,
# knocking, then pictures, sound and its controller. The stand-in prints no address. This game's log and pictures
# show this PC's invite code and half of its internet address: they stay on this PC.
#   sh tools/realhost.sh NAME SECONDS REPO "arguments for the stand-in" [os] [firewall] ["NAME=value;..."] [host script]
# SECONDS is how long the stand-in stays once it is in; the game runs two minutes longer (the runner needs a while
# to start). os: ubuntu-latest (default), windows-latest, macos-latest. firewall: "block" (windows only) or "-".
# GRACE=<seconds> in the environment: how much longer than the stand-in's stay the game goes on hosting (130 unless
# given; a macOS runner has taken five minutes to start).
cd "$(dirname "$0")/.."
N=${1:-realhost}; SECS=${2:-60}; REPO=$3; ARGS=$4; OS=${5:-ubuntu-latest}; FW=${6:--}; VARS=$7; SCRIPT=${8:-scripts/online/host_long.txt}
[ "$FW" = "-" ] && FW=""
GRACE=${GRACE:-130}
if grep -v "[\\\\#]" out/hold_while.txt 2>/dev/null | tr -d "\r" | while read -r g; do [ -n "$g" ] && tasklist | grep -iF "$g"; done | grep -q .; then echo "nothing is run: a program of out/hold_while.txt runs"; exit 0; fi
mkdir -p runs/$N
(timeout $((SECS + GRACE + 70)) powershell -NoProfile -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds $((SECS + GRACE)) -Name $N -Level "03_Streets_South\\03a_Streets" \
  -Script $SCRIPT -Priority Normal -Tail 0 -FpsCap 60 -Width 1280 -Height 720 -More "coop = 2" \
  -Vars "S2_TEST_NAME=HOSTPC;S2_TEST_SCRIPT_FROM_LEVEL=1;S2_TEST_SCRIPT_WAITS=1;$VARS" > runs/$N.out 2>&1) &
sleep 6
N="$N" SECS="$SECS" REPO="$REPO" ARGS="$ARGS" OS="$OS" FW="$FW" GRACE="$GRACE" python - <<'PY'
import glob, json, os, re, subprocess, sys, time
name, secs, repo, args, osname, fw = (os.environ[k] for k in ("N", "SECS", "REPO", "ARGS", "OS", "FW"))
def newest():
    logs = sorted(glob.glob("out/build/release/logs/suffering2*.log"), key=os.path.getmtime)
    return open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
code, level = "", False
for _ in range(90):
    text = newest()
    m = re.findall(r"meet: this game's invite code is (\S+)", text)
    code = m[-1] if m else ""
    level = "level: a level is in play" in text
    if code and level:
        break
    time.sleep(1)
print("the game has %s and %s" % ("an invite code from the meeting point" if code else "NO invite code", "a level in play" if level else "NO level in play"), flush=True)
if not code:
    sys.exit(0)
def gh(*a, timeout=60):
    return subprocess.run(["gh"] + list(a), capture_output=True, text=True, timeout=timeout)
before = gh("run", "list", "-R", repo, "--workflow", "friend.yml", "--limit", "1", "--json", "databaseId").stdout
before = (json.loads(before or "[]") or [{}])[0].get("databaseId")
r = gh("workflow", "run", "friend.yml", "-R", repo, "-f", "code=" + code, "-f", "seconds=" + secs, "-f", "args=" + args, "-f", "os=" + osname, "-f", "firewall=" + fw)
if r.returncode:
    print("the workflow could not be started: " + (r.stderr or r.stdout).strip().replace(code, "(the code)")); sys.exit(0)
started = time.time()
run = None
for _ in range(40):
    time.sleep(3)
    out = gh("run", "list", "-R", repo, "--workflow", "friend.yml", "--limit", "1", "--json", "databaseId,status,conclusion").stdout
    runs = json.loads(out or "[]")
    if runs and runs[0]["databaseId"] != before:
        run = runs[0]; break
if not run:
    print("the workflow's run did not appear"); sys.exit(0)
print("the runner's job is %s (run %s)" % (run["status"], run["databaseId"]), flush=True)
end = time.time() + int(secs) + int(os.environ.get("GRACE", "130")) + 40
while time.time() < end:
    out = gh("run", "view", str(run["databaseId"]), "-R", repo, "--json", "status,conclusion").stdout
    st = json.loads(out or "{}")
    if st.get("status") == "completed":
        print("the runner's job ended %s after %.0f s" % (st.get("conclusion"), time.time() - started), flush=True)
        break
    time.sleep(5)
else:
    print("the runner's job did not end in time")
d = os.path.join("runs", name)
gh("run", "download", str(run["databaseId"]), "-R", repo, "-n", "report", "-D", d, timeout=120)
log = gh("run", "view", str(run["databaseId"]), "-R", repo, "--log", timeout=120).stdout
lines = [re.sub(r"^[^\t]*\t[^\t]*\t\S+ ?", "", l) for l in log.splitlines() if "\tThe stand-in joins\t" in l or "Windows Firewall" in l.split("\t")[1:2]]
open(os.path.join(d, "runner_log.txt"), "w", encoding="utf-8").write("\n".join(lines).replace(code, "(the code)") + "\n")
rep = os.path.join(d, "report.txt")
if os.path.exists(rep):
    print(open(rep, encoding="utf-8").read().replace(code, "(the code)"))
else:
    print("no report came back; the runner's log:\n" + "\n".join(lines[-40:]).replace(code, "(the code)"))
PY
wait
grep "exited\|nothing is run\|no test run\|stopped after" runs/$N.out
p=$(grep -h "pictures to" "runs/$N/log.txt" 2>/dev/null | sed 's/.*pictures to \([a-z0-9_]*\) .*/\1/')
[ -n "$p" ] && cp out/build/release/logs/"$p"/mark_*.jpg "runs/$N/" 2>/dev/null
grep -h "net: internet:\|meet: this game's invite code\|coop: .* joined from\|coop: the joined player\|online: the joined\|net: a game calls\|net: the meeting point names" "runs/$N/log.txt" 2>/dev/null \
  | sed 's/^\[ *\([0-9.]*\)\] \[[a-z]*\] \[[a-z0-9]*\] /  \1 /' | sed 's/invite code is [A-Z]*-[0-9]*/invite code is (a code)/; s/[0-9]\{1,3\}\.[0-9]\{1,3\}\.[0-9x]\{1,3\}\.[0-9x]\{1,3\}/(an address)/g' | cut -c1-240 | head -30
echo "exceptions: $(grep -c "exception\|EXCEPTION" "runs/$N/log.txt" 2>/dev/null)"
