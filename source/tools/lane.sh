#!/bin/sh
# A list of online test games, one after another, each with two hidden copies behind the test's routers
# (tools/pairrun.sh, tools/pair.ps1):
#   sh tools/lane.sh LANE CASEFILE [PART OF]
# LANE is the set of loopback addresses the games use (0, 1, ...): two lists can run at once on two lanes. With
# PART and OF (0 2 and 1 2) only every OF-th game of the file is played, so that one file is shared out to lanes.
# A case is one line:
#   name|seconds|host's script|friend's script|host's variables|friend's variables|more for pair.ps1|router A|router B
# ("-" for none; the routers default to "one,port"; "127.L." in a router is this lane's 127.<lane>.; "direct" as router
# A: no routers, the friend joins by the host's address, for the games that are about speed: the routers are a
# program of the test's own that needs a good part of a core at 120 large pictures a second). Among the
# "more": MENUJOIN (the joining copy does not join by itself: its script goes through its menu), MEETLATE=<seconds>
# (the stand-in meeting point names the friend to the host so late), LEVEL=<level> (the host starts there). An
# argument with a space in it cannot be given here. The first game of a run copies the new build in (not with
# KEEP=1 in the environment). The outcome of each game is a few lines; the logs are in runs\<name>.
cd "$(dirname "$0")/.."
lane=$1; cases=$2; part=${3:-0}; of=${4:-1}
first="-Refresh"; [ -n "$KEEP" ] && first=""
i=0
while IFS='|' read -r name secs hs js hv jv more ra rb; do
  case "$name" in ""|\#*) continue;; esac
  i=$((i + 1))
  [ $(((i - 1) % of)) -eq "$part" ] || continue
  echo "== $name"
  [ "$more" = "-" ] && more=""
  set --
  level=""
  case "$more" in *MENUJOIN*) more=$(echo "$more" | sed 's/MENUJOIN//'); set -- -Join "" -JoinCode "";; esac
  case "$more" in *MEETLATE=*) late=$(echo "$more" | sed 's/.*MEETLATE=\([0-9.]*\).*/\1/'); more=$(echo "$more" | sed 's/MEETLATE=[0-9.]*//'); set -- "$@" -MeetArgs "--late $late";; esac
  case "$more" in *LEVEL=*) level=$(echo "$more" | sed 's/.*LEVEL=\([^ ]*\).*/\1/'); more=$(echo "$more" | sed 's/LEVEL=[^ ]*//');; esac
  ra=$(echo "${ra:-one,port}" | sed "s/127\.L\./127.$lane./g"); rb=$(echo "${rb:-one,port}" | sed "s/127\.L\./127.$lane./g")
  # shellcheck disable=SC2086
  LEVEL="$level" RA="$ra" RB="$rb" sh tools/pairrun.sh "$name" "$secs" "$hs" "$js" "$hv" "$jv" -Lane $lane $first $more "$@" < /dev/null
  first=""
done < "$cases"
echo "== lane $lane done"
