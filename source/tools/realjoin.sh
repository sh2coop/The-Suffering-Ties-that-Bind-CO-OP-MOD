#!/bin/sh
# Test: the JOINING side of the real game over the real internet. The other half of tools/realhost.sh: a stand-in for
# a host's game (tools/robothost.py) runs on a hosted runner somewhere else on the internet (the workflow "friend" of
# the private repository REPO with tool=host), under an invite code that this script asks the meeting point for first
# (with a made-up address and a secret that the stand-in takes the code over with). When the stand-in has the code,
# one hidden game on this PC joins with it from its main menu, as a friend's game would: the meeting point, its
# opening packets, its address for the host, knocks, then its controller. The stand-in sends no pictures: the game
# says "Connected ... waiting for the first picture", which is all this test asks.
# This game's log shows the invite code and half of its internet address: it stays on this PC.
#   sh tools/realjoin.sh NAME SECONDS REPO ["arguments for the stand-in host"] [os] ["NAME=value;..."] [firewall]
# firewall: "block" (windows-latest only): Windows' firewall there refuses the stand-in's program and its port.
cd "$(dirname "$0")/.."
N=${1:-realjoin}; SECS=${2:-30}; REPO=$3; ARGS=$4; OS=${5:-ubuntu-latest}; VARS=$6; FW=$7
if grep -v "[\\\\#]" out/hold_while.txt 2>/dev/null | tr -d "\r" | while read -r g; do [ -n "$g" ] && tasklist | grep -iF "$g"; done | grep -q .; then echo "nothing is run: a program of out/hold_while.txt runs"; exit 0; fi
mkdir -p runs/$N
N="$N" SECS="$SECS" REPO="$REPO" ARGS="$ARGS" OS="$OS" VARS="$VARS" FW="$FW" python - <<'PY'
import json, os, re, secrets, subprocess, sys, time, urllib.request
name, secs, repo, args, osname, more = (os.environ[k] for k in ("N", "SECS", "REPO", "ARGS", "OS", "VARS"))
MEET = "https://s2-meet.meeting-point.workers.dev"
def post(path, body, timeout=6.0):
    req = urllib.request.Request(MEET + path, data=json.dumps(body).encode(), headers={"content-type": "application/json", "user-agent": "S2-coop"}, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, json.loads(r.read().decode() or "{}")
    except urllib.error.HTTPError as e:
        return e.code, {}
    except Exception:
        return 0, {}
def gh(*a, timeout=60):
    return subprocess.run(["gh"] + list(a), capture_output=True, text=True, timeout=timeout)
secret = secrets.token_hex(16)
PLACE = "192.0.2.1:27025"        # (an address of the range kept for examples: nobody is there)
status, answer = post("/host", {"addr": PLACE, "secret": secret})
code = answer.get("code", "")
print("the meeting point %s" % ("gave a code for the stand-in host" if code else "gave NO code (%d)" % status), flush=True)
if not code:
    sys.exit(0)
def clean(text):
    return text.replace(code, "(the code)").replace(secret, "(the secret)")
before = gh("run", "list", "-R", repo, "--workflow", "friend.yml", "--limit", "1", "--json", "databaseId").stdout
before = (json.loads(before or "[]") or [{}])[0].get("databaseId")
r = gh("workflow", "run", "friend.yml", "-R", repo, "-f", "tool=host", "-f", "code=" + code, "-f", "seconds=" + secs, "-f", "args=--secret %s %s" % (secret, args), "-f", "os=" + osname, "-f", "firewall=" + os.environ.get("FW", ""))
if r.returncode:
    print("the workflow could not be started: " + clean((r.stderr or r.stdout).strip())); sys.exit(0)
run = None
for _ in range(40):
    time.sleep(3)
    runs = json.loads(gh("run", "list", "-R", repo, "--workflow", "friend.yml", "--limit", "1", "--json", "databaseId,status,conclusion").stdout or "[]")
    if runs and runs[0]["databaseId"] != before:
        run = runs[0]; break
if not run:
    print("the workflow's run did not appear"); sys.exit(0)
print("the runner's job is %s (run %s)" % (run["status"], run["databaseId"]), flush=True)
# the stand-in has the code when the meeting point names another place for it than the made-up one
taken = False
t0 = time.time()
while time.time() - t0 < 150:
    status, answer = post("/join", {"code": code})
    if status == 200 and answer.get("host") and answer["host"] != PLACE:
        taken = True; break
    time.sleep(2)
print("the stand-in host %s after %.0f s" % ("has the code" if taken else "did NOT take the code over", time.time() - t0), flush=True)
game = None
if taken:
    v = "S2_TEST_NAME=FRIENDPC;S2_COOP_JOIN_CODE=%s%s" % (code, (";" + more) if more else "")
    game = subprocess.Popen(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "tools/run.ps1", "-Seconds", str(int(secs) + 25), "-Name", name, "-Priority", "Normal",
                             "-Tail", "0", "-FpsCap", "60", "-Width", "1280", "-Height", "720", "-Vars", v], stdout=open("runs/%s.out" % name, "w"), stderr=subprocess.STDOUT)
end = time.time() + int(secs) + 200
while time.time() < end:
    st = json.loads(gh("run", "view", str(run["databaseId"]), "-R", repo, "--json", "status,conclusion").stdout or "{}")
    if st.get("status") == "completed":
        print("the runner's job ended %s" % st.get("conclusion"), flush=True)
        break
    time.sleep(5)
else:
    print("the runner's job did not end in time")
if game:
    try:
        game.wait(timeout=120)
    except subprocess.TimeoutExpired:
        print("the game's test run did not end in time")
d = os.path.join("runs", name)
gh("run", "download", str(run["databaseId"]), "-R", repo, "-n", "report", "-D", d, timeout=120)
rep = os.path.join(d, "report.txt")
print(clean(open(rep, encoding="utf-8").read()) if os.path.exists(rep) else "no report came back")
post("/stop", {"code": code, "secret": secret}, 3.0)
PY
grep "exited\|nothing is run\|no test run\|stopped after" runs/$N.out 2>/dev/null
grep -h "net: internet:\|the way to the internet\|first knocks live\|is heard\|knocks travel\|answers from\|No direct\|no direct\|could not be made\|coop: joined\|coop: left\|meet: the meeting point knows\|address is left\|no picture yet\|net: the host's game" "runs/$N/log.txt" 2>/dev/null \
  | sed 's/^\[ *\([0-9.]*\)\] \[[a-z]*\] \[[a-z0-9]*\] /  \1 /' | sed 's/the code [A-Z]*-[0-9]*/the code (a code)/; s/[0-9]\{1,3\}\.[0-9]\{1,3\}\.[0-9x]\{1,3\}\.[0-9x]\{1,3\}\(:[0-9]*\)\{0,1\}/(an address)/g' | cut -c1-240 | head -30
echo "exceptions: $(grep -c "exception\|EXCEPTION" "runs/$N/log.txt" 2>/dev/null)"
