# Test: an online game on one PC. Two hidden copies of the game, each from a folder of its own (out\pair\host and
# out\pair\join: own settings, logs, cmd file and controller script; the game's data is shared by links): one hosts,
# the other joins it over this PC's own loopback address. Nothing of it leaves the PC, and with S2_COOP_BIND set to
# 127.0.0.1 (always, here) Windows' firewall has nothing to ask.
#   powershell -File tools\pair.ps1 -Name pair1 -Level "03_Streets_South\03a_Streets" -Seconds 70 `
#       -HostScript scripts\stack_p1.txt -JoinScript scripts\stack_p2.txt -Shots 30,45
# -Join ""        the copy does not join by itself: its controller script goes through the menus, as a player does
# -JoinAfter n    the joining copy starts n seconds after the host. Without it: as soon as the host's log says that
#                 it hosts (started together, the joining copy sometimes had the game's port first, and the host
#                 could not host: a second copy of the game on one PC is the test's own trouble, not a player's)
# -JoinSeconds n  ... and is stopped after n seconds of its own (0: with the host)
# -Again n        ... and a new joining copy is started n seconds after the host (a player who comes back)
# -AgainVars      environment variables of that second copy alone, on top of -JoinVars ("NAME=": that one is not set)
# -Shots          seconds after the host's start at which both games save their own 640 x 480 frame (CAPTURE), and
#                 a picture of each game's window as its player sees it is taken (host_window_<s>.png, join_window_<s>.png)
# -HostVars, -JoinVars   environment variables, "NAME=value;NAME2=value" ("{proj}" in a value is the project's folder)
# -HostMore, -JoinMore   lines for each game's settings.toml, "coop = 2;invert_pitch = 1"
# -Save           a save folder of the build tree's (hdd\E\UDATA\4d57002c\<name>): the host's only save
# -RouterA, -RouterB   the two games are put behind two home routers of the test's own (tools\natsim.py, where the
#                 kinds are listed: "one,port", "sequential,port", "random,address,rebind=20", "blocked"; -RouterB
#                 "same": both games behind router A) and find each other through an invite code and a meeting
#                 point, as two PCs on the internet do. The host's game is 127.0.0.2, the friend's 127.0.0.3.
# -Meet           with routers: "local" (tools\meetlocal.py on this PC, the default), "real" (the game's own meeting
#                 point on the internet; the addresses it is shown are the test's made-up ones), "none" (an address
#                 where nothing answers), "off" (no meeting point is set up)
# -MeetArgs       more for meetlocal.py ("--late 5"); -MeetForget n: the host's code is forgotten there after n seconds
# -JoinCode       the code the joining copy joins with (default: the host's own; "" with -Join "": its script joins)
# -HostQuit n, -JoinQuit n   at that second (the host's clock) the game is ended as its player would end it (the cmd
#                 file's QUIT), not stopped from outside: it has its last words. After -HostQuit the run goes on for
#                 eight seconds, to see what the joining copy makes of it.
# -HostKill n     at that second the host's game is stopped without a word (a crash, a power cut); the run goes on to
#                 its end, to see what the joining copy makes of it
# -FreezeHost t:n, -FreezeJoin t:n   at second t (the host's clock) that game stands still for n seconds (tools\freeze.py):
#                 its PC sleeps, or the program hangs
# -StarveHost t:n[:mb], -StarveJoin t:n[:mb]   at second t that game gets only so many MB more (1) for n seconds
#                 (tools\starve.py): all of its PC's memory is given out
# -Robot "args"   in place of the joining copy of the game: tools\robotfriend.py, the stand-in for a friend's game that a
#                 machine without the game can run (routers only; its report is robot.txt; "args" are its arguments
#                 without their dashes, such as "seconds=60 presses=5:LS:2 second-knock": a value that begins with
#                 a dash would be taken for one of this script's own parameters)
# The result is in runs\<Name>: host_log.txt, join_log.txt, the frames (host_<time>.bmp, join_<time>.bmp), the picture
# the joined game was handed (shown_<seconds>.bmp), each game's detail record and marked pictures, and the settings
# files as the games left them. Like the other runners it stops only games it started itself.
param(
    [string]$Name = "pair",
    [string]$Level = "",
    [int]$Seconds = 60,
    [string]$Join = "127.0.0.1",
    [string]$HostScript = "",
    [string]$HostScript2 = "",
    [string]$JoinScript = "",
    [string]$HostVars = "",
    [string]$JoinVars = "",
    [string]$HostMore = "coop = 2",
    [string]$JoinMore = "",
    [int]$HostWidth = 1280, [int]$HostHeight = 720,
    [int]$JoinWidth = 1280, [int]$JoinHeight = 720,
    [double]$JoinAfter = -1,
    [double]$JoinSeconds = 0,
    [double]$Again = 0,
    [string]$AgainVars = "",
    [string]$Shots = "",
    [string]$Dumps = "10,20,30",
    [string]$Save = "",
    [int]$FpsCap = 60,
    [string]$HostFps = "", [string]$JoinFps = "",      # each copy's own frame-rate cap ("": -FpsCap; 0 is No limit, 1 the monitor's)
    [string]$HostVsync = "false", [string]$JoinVsync = "false",
    [string]$HostMode = "windowed", [string]$JoinMode = "windowed",   # 'windowed', 'borderless', 'fullscreen' (a hidden test never changes the monitor's mode)
    [string]$Priority = "BelowNormal",   # "Normal" for a short check while other programs keep every core busy
    [string]$RouterA = "",
    [string]$RouterB = "",
    [string]$Meet = "local",
    [string]$MeetArgs = "",
    [double]$MeetForget = 0,
    [string]$Code = "WOLF-4271",
    [string]$JoinCode = "*",
    [double]$HostQuit = 0,
    [double]$JoinQuit = 0,
    [double]$HostKill = 0,
    [string]$FreezeHost = "", [string]$FreezeJoin = "",
    [string]$StarveHost = "", [string]$StarveJoin = "",
    [string]$Robot = "",
    [string]$RobotHost = "",   # in place of the hosting copy of the game: tools\robothost.py behind router A ("seconds=30 wait=60"); needs the routers and the local meeting point
    [int]$Lane = 0,      # a second test at the same time: its own folder (out\pair<n>) and its own addresses (127.<n>.x.x)
    [switch]$Refresh
)
$proj = Split-Path -Parent $PSScriptRoot
$rel = Join-Path $proj "out\build\release"
$pair = Join-Path $proj ("out\pair" + $(if ($Lane) { "$Lane" } else { "" }))
$pairs = Join-Path $proj "out\pair"   # (every lane's folder begins so: another lane's games are left alone)
$hunt = Join-Path $proj "out\hunt"
$net = "127.$Lane."
foreach ($g in Get-Process Suffering2 -ErrorAction SilentlyContinue) {
    $path = try { $g.Path } catch { "" }
    # (A game that is starting or ending at this moment, the other lane's most likely, has no path that can be read:
    # it is looked at again for three seconds. Test game s01t of 2026-12-23 was not played because of one.)
    for ($look = 0; $g -and -not $path -and $look -lt 10; $look++) {
        Start-Sleep -Milliseconds 300
        $g = Get-Process -Id $g.Id -ErrorAction SilentlyContinue
        $path = try { $g.Path } catch { "" }
    }
    if (-not $g) { continue }
    if (-not $path -and $g.Threads.Count -eq 0) { continue }
    if ($path -and $path.StartsWith($pair + "\", [StringComparison]::OrdinalIgnoreCase)) { Stop-Process -Id $g.Id -Force }
    elseif ($path -and ($path.StartsWith($rel, [StringComparison]::OrdinalIgnoreCase) -or $path.StartsWith($hunt, [StringComparison]::OrdinalIgnoreCase) -or $path.StartsWith($pairs, [StringComparison]::OrdinalIgnoreCase))) { }
    else { "The game is running and no test started it (process $($g.Id)): nothing is run."; exit 3 }
}
$dst = Join-Path $proj ("runs\" + $Name)
New-Item -ItemType Directory -Force $dst | Out-Null
Get-ChildItem $dst -File -ErrorAction SilentlyContinue | Remove-Item -Force

function Prepare($side, $width, $height, $more, $fps, $vsync, $mode) {
    if ($fps -eq "") { $fps = $FpsCap }
    $dir = Join-Path $pair $side
    New-Item -ItemType Directory -Force $dir | Out-Null
    $exe = Join-Path $dir "Suffering2.exe"
    if ($Refresh -or -not (Test-Path $exe)) {
        foreach ($f in "Suffering2.exe", "Suffering2.dll", "Suffering2.pdb", "sdk_dir.txt") {
            if (Test-Path (Join-Path $rel $f)) { Copy-Item (Join-Path $rel $f) (Join-Path $dir $f) -Force }
        }
    }
    (Get-Item (Join-Path $dir "Suffering2.dll")).LastWriteTime = (Get-Item $exe).LastWriteTime.AddSeconds(1)
    foreach ($d in "assets", "textures", "sound", "characters", "skins", "compiler", "music", "movies") {
        $to = Join-Path $dir $d
        if (-not (Test-Path $to) -and (Test-Path (Join-Path $rel $d))) { cmd /c mklink /J "$to" (Join-Path $rel $d) | Out-Null }
    }
    if (-not (Test-Path (Join-Path $dir "shader_cache"))) { Copy-Item (Join-Path $rel "shader_cache") (Join-Path $dir "shader_cache") -Recurse -Force }
    $h = Join-Path $dir "hdd"
    if (-not (Test-Path $h)) { Copy-Item (Join-Path $rel "hdd") $h -Recurse -Force }
    Set-Content (Join-Path $dir "pad_script.txt") ""
    Set-Content (Join-Path $dir "pad_script2.txt") ""
    Set-Content (Join-Path $dir "cmd") ""
    Set-Content (Join-Path $dir "settings.toml") (@("display_mode = '$mode'", "width = $width", "height = $height", "vsync = $vsync", "fps_cap = $fps") + @($more -split ";" | Where-Object { $_ -ne "" }))
    $cap = Join-Path $dir "cap"
    if (Test-Path $cap) { Get-ChildItem $cap | Remove-Item -Recurse -Force } else { New-Item -ItemType Directory -Force $cap | Out-Null }
    New-Item -ItemType Directory -Force (Join-Path $dir "logs") | Out-Null
    return $dir
}
function Start-Game($dir, $vars) {
    $set = @()
    foreach ($k in $vars.Keys) { Set-Item -Path ("Env:" + $k) -Value $vars[$k]; $set += $k }
    $p = Start-Process -FilePath (Join-Path $dir "Suffering2.exe") -WorkingDirectory $dir -PassThru
    try { $p.PriorityClass = $Priority } catch {}
    foreach ($k in $set) { Remove-Item ("Env:" + $k) -ErrorAction SilentlyContinue }
    return $p
}
function Vars($text, $base) {
    foreach ($pairText in ($text -split ";" | Where-Object { $_ -match "=" })) {
        $k, $v = $pairText -split "=", 2
        $base[$k.Trim()] = (($v.Trim() -replace "~", "|").Replace("{proj}", $proj))
    }
    return $base
}
function Send-Cmd($dir, [string]$text) {
    for ($try = 0; $try -lt 20; $try++) {
        try { Set-Content (Join-Path $dir "cmd") $text -ErrorAction Stop; return } catch { Start-Sleep -Milliseconds 30 }
    }
}
function Logs($dir) { @(Get-ChildItem (Join-Path $dir "logs") -File -ErrorAction SilentlyContinue | ForEach-Object Name) }

$hostDir = Prepare "host" $HostWidth $HostHeight $HostMore $HostFps $HostVsync $HostMode
$joinDir = Prepare "join" $JoinWidth $JoinHeight $JoinMore $JoinFps $JoinVsync $JoinMode
if ($Save -ne "") {   # the host's one save
    $saves = Join-Path $hostDir "hdd\E\UDATA\4d57002c"
    Get-ChildItem $saves -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch "^1B2E" } | Remove-Item -Recurse -Force
    Copy-Item (Join-Path $rel ("hdd\E\UDATA\4d57002c\" + $Save)) (Join-Path $saves $Save) -Recurse -Force
}
if ($HostScript -ne "") { Copy-Item (Join-Path $proj $HostScript) (Join-Path $hostDir "pad_script.txt") -Force }
if ($HostScript2 -ne "") { Copy-Item (Join-Path $proj $HostScript2) (Join-Path $hostDir "pad_script2.txt") -Force }
if ($JoinScript -ne "") { Copy-Item (Join-Path $proj $JoinScript) (Join-Path $joinDir "pad_script.txt") -Force }
# (a game of before that was ended by force while it tried the graphics card's video unit leaves a mark, and this one
# would leave the card alone: video.cpp, TryMark)
foreach ($d in $hostDir, $joinDir) { foreach ($m in "packs", "unpacks") { Remove-Item (Join-Path $d "logs\graphics_card_$m.txt") -Force -ErrorAction SilentlyContinue } }
$hostBefore = Logs $hostDir
$joinBefore = Logs $joinDir

$hv = @{ XBE_TEST_HIDDEN = "1"; S2_COOP_BIND = "127.0.0.1"; S2_LEVEL = $Level; XBE_CAPTURE_DIR = (Join-Path $hostDir "cap"); XBE_PERF = "1"; S2_TEST_NAME = "HOSTPC"; S2_STUN = "off"; S2_MEET_URL = "off" }
$jv = @{ XBE_TEST_HIDDEN = "1"; S2_COOP_BIND = "127.0.0.1"; XBE_CAPTURE_DIR = (Join-Path $joinDir "cap"); XBE_PERF = "1"; S2_TEST_NAME = "FRIENDPC"; S2_STUN = "off"; S2_MEET_URL = "off"
         S2_JOIN_DUMP = (Join-Path $dst "shown.bmp"); S2_JOIN_DUMPS = $Dumps }
$helpers = @()
$codeFile = Join-Path $dst "code.txt"
$routers = $RouterA -ne "" -or $RouterB -ne ""
if ($routers) {
    # the test's own internet: two routers and the address servers, and a meeting point
    if ($RouterA -eq "") { $RouterA = "one,port" }
    if ($RouterB -eq "") { $RouterB = "one,port" }
    # (looked at once it is started: a game without its routers cannot connect and would count as a fault of the
    # game's; what stopped them is in natsim_err.txt)
    $natUp = $false
    foreach ($go in 1..3) {
        $nat = Start-Process -FilePath python -ArgumentList @(('"' + (Join-Path $PSScriptRoot "natsim.py") + '"'), "--a", $RouterA, "--b", $RouterB, "--lane", "$Lane", "--log", ('"' + (Join-Path $dst "natsim.txt") + '"')) -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $dst "natsim_err.txt")
        foreach ($wait in 1..40) {
            Start-Sleep -Milliseconds 150
            $said = Join-Path $dst "natsim.txt"
            if ((Test-Path $said) -and (Get-Content $said -ErrorAction SilentlyContinue | Where-Object { $_ -match "router B" })) { $natUp = $true; break }
            if ($nat.HasExited) { break }
        }
        if ($natUp) { break }
        "the stand-in routers did not start (try $go)"
        if (-not $nat.HasExited) { Stop-Process -Id $nat.Id -Force -ErrorAction SilentlyContinue }
        Get-Content (Join-Path $dst "natsim_err.txt") -ErrorAction SilentlyContinue | Select-Object -Last 2
        Start-Sleep -Seconds 2
    }
    $helpers += $nat.Id
    $same = @($RouterB -split "," | ForEach-Object { $_.Trim() }) -contains "same"
    $meetA = "off"; $meetB = "off"
    if ($Meet -eq "local") {
        $mport = 8777 + 10 * $Lane
        $margs = @(('"' + (Join-Path $PSScriptRoot "meetlocal.py") + '"'), "--port", "$mport", "--code", $Code, "--log", ('"' + (Join-Path $dst "meet.txt") + '"')) + @($MeetArgs -split " " | Where-Object { $_ -ne "" })
        if ($MeetForget -gt 0) { $margs += @("--forget", "$MeetForget") }
        $mp = Start-Process -FilePath python -ArgumentList $margs -WindowStyle Hidden -PassThru
        $helpers += $mp.Id
        $meetA = "http://127.0.0.1:$mport/from/${net}10.1"
        $meetB = if ($same) { $meetA } else { "http://127.0.0.1:$mport/from/${net}10.2" }
    } elseif ($Meet -eq "none") { $meetA = "http://127.0.0.1:8779"; $meetB = $meetA }
    foreach ($v in $hv, $jv) { $v["S2_STUN"] = "${net}9.1:3478,${net}9.2:3478,${net}9.3:3478"; $v["S2_COOP_STRICT"] = "1" }
    $hv["S2_COOP_BIND"] = "${net}0.2"; $jv["S2_COOP_BIND"] = "${net}0.3"
    if ($Meet -eq "real") { $hv.Remove("S2_MEET_URL"); $jv.Remove("S2_MEET_URL") } else { $hv["S2_MEET_URL"] = $meetA; $jv["S2_MEET_URL"] = $meetB }
    if ($JoinCode -eq "*") { $JoinCode = if ($Join -eq "") { "" } elseif ($Meet -eq "local") { $Code } else { "@" + $codeFile } }
    if ($JoinCode -ne "") { $jv["S2_COOP_JOIN_CODE"] = $JoinCode }
    Start-Sleep -Milliseconds 1200
    "routers: A $RouterA, B $RouterB; meeting point: $Meet"
} elseif ($Join -ne "") { $jv["S2_COOP_JOIN"] = $Join }
$hv = Vars $HostVars $hv
$jv = Vars $JoinVars $jv

$started = @()
if ($RobotHost -ne "") {
    # the stand-in for a host's game, behind router A as the hosting copy would be; it takes the meeting point's code
    $hargs = @(('"' + (Join-Path $PSScriptRoot "robothost.py") + '"'), "--bind", "${net}0.2", "--port", "27025", "--stun", "${net}9.1:3478,${net}9.2:3478,${net}9.3:3478",
               "--code", $Code, "--secret", "00112233445566778899aabbccddeeff", "--meet", $meetA, "--out", ('"' + (Join-Path $dst "robothost.txt") + '"'))
    foreach ($word in ($RobotHost -split " " | Where-Object { $_ -ne "" })) {
        $k, $v = $word -split "=", 2
        $hargs += "--$k"
        if ($null -ne $v) { $hargs += $v }
    }
    $hp = Start-Process -FilePath python -ArgumentList $hargs -WindowStyle Hidden -PassThru
    $helpers += $hp.Id
    "the stand-in for the host's game: process $($hp.Id)"
} else {
    $hp = Start-Game $hostDir $hv
    $started += $hp.Id
    "host: process $($hp.Id)"
}
$start = Get-Date
$jp = $null
$joinStart = $null
$joinedOnce = $false
$againDone = $Again -le 0
$todo = @($Shots -split "," | Where-Object { $_ -ne "" } | ForEach-Object { [double]$_ } | Sort-Object)
$hostGone = $null; $joinGone = $null
$hostAsked = $false; $joinAsked = $false; $joinStopped = $false; $hostKilled = $false
$freeze = @()
if ($StarveHost -ne "") { $a, $b = $StarveHost -split ":", 2; $b = $b -replace ":", " "; $freeze += @{ who = "host"; at = [double]$a; for = $b; done = $false; by = "starve.py" } }
if ($StarveJoin -ne "") { $a, $b = $StarveJoin -split ":", 2; $b = $b -replace ":", " "; $freeze += @{ who = "join"; at = [double]$a; for = $b; done = $false; by = "starve.py" } }
if ($FreezeHost -ne "") { $a, $b = $FreezeHost -split ":"; $freeze += @{ who = "host"; at = [double]$a; for = $b; done = $false } }
if ($FreezeJoin -ne "") { $a, $b = $FreezeJoin -split ":"; $freeze += @{ who = "join"; at = [double]$a; for = $b; done = $false } }
# (the tests give way to the programs of out\hold_while.txt, tools\memwait.py: one that comes up ends this run at once)
. (Join-Path $PSScriptRoot "giveway.ps1")
$looked = 0
while (((Get-Date) - $start).TotalSeconds -lt $Seconds) {
    $t = ((Get-Date) - $start).TotalSeconds
    if ($t - $looked -ge 2) { $looked = $t; $plays = Find-Player; if ($plays) { "given way at {0:N0} s: {1} runs" -f $t, $plays; break } }
    if ($HostQuit -gt 0 -and -not $hostAsked -and $t -ge $HostQuit) { $hostAsked = $true; Send-Cmd $hostDir "QUIT"; "the host's game is asked to end at {0:N1} s" -f $t }
    if ($JoinQuit -gt 0 -and -not $joinAsked -and $t -ge $JoinQuit -and $jp -and -not $jp.HasExited) { $joinAsked = $true; Send-Cmd $joinDir "QUIT"; "the joining copy is asked to end at {0:N1} s" -f $t }
    if ($HostKill -gt 0 -and -not $hostKilled -and $t -ge $HostKill -and -not $hp.HasExited) { $hostKilled = $true; Stop-Process -Id $hp.Id -Force; "the host's game is stopped without a word at {0:N1} s" -f $t }
    foreach ($f in $freeze) {
        $g = if ($f.who -eq "host") { $hp } else { $jp }
        if ($f.done -or $t -lt $f.at -or -not $g -or $g.HasExited) { continue }
        $f.done = $true
        $fz = Start-Process -FilePath python -ArgumentList @(('"' + (Join-Path $PSScriptRoot $(if ($f.by) { $f.by } else { "freeze.py" })) + '"'), "$($g.Id)", $f.for) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $dst "$(if ($f.by) { "starve" } else { "freeze" })_$($f.who).txt")
        $helpers += $fz.Id
        "the $($f.who)'s game $(if ($f.by) { "gets no more memory" } else { "stands still" }) for $($f.for) s from {0:N1} s on" -f $t
    }
    if ($hp.HasExited -and $hostGone -eq $null) {
        $hostGone = $t; "the host's game exited after {0:N1} s, code {1}" -f $t, $hp.ExitCode
        if (-not $hostAsked -and -not $hostKilled) { break }
    }
    if ($hostAsked -and $t -ge $HostQuit + 8) { break }
    $hostReady = $JoinAfter -ge 0 -or ($RobotHost -ne "" -and $t -ge 4)
    $log = $null
    if (-not $joinedOnce -or ($routers -and -not (Test-Path $codeFile))) {
        $log = Get-ChildItem (Join-Path $hostDir "logs") -File -Filter "*.log" -ErrorAction SilentlyContinue | Where-Object { $hostBefore -notcontains $_.Name -and $_.Name -notlike "*detail*" } | Sort-Object LastWriteTime | Select-Object -Last 1
    }
    if ($routers -and $log -and -not (Test-Path $codeFile)) {   # the host's invite code, for the copy that joins with it
        $m = Select-String -Path $log.FullName -Pattern "meet: this game's invite code is ([A-Z]{4}-\d{4})" | Select-Object -First 1
        if ($m) { Set-Content $codeFile $m.Matches[0].Groups[1].Value -NoNewline; "the host's invite code is there after {0:N1} s" -f $t }
    }
    if (-not $joinedOnce -and -not $hostReady) {
        if ($log -and (Select-String -Path $log.FullName -Pattern "coop: hosting on UDP port" -Quiet)) { $hostReady = $true }
        elseif ($t -gt 60) { "the host's game did not say that it hosts within 60 s: the joining copy is started all the same"; $hostReady = $true }
    }
    if (-not $joinedOnce -and $hostReady -and $t -ge $JoinAfter -and $Robot -ne "") {
        # the stand-in for the friend's game, behind router B as the joining copy would be
        $rcode = if ($Meet -eq "local") { $Code } elseif (Test-Path $codeFile) { Get-Content $codeFile -Raw } else { "" }
        if ($rcode -ne "") {
            $rargs = @(('"' + (Join-Path $PSScriptRoot "robotfriend.py") + '"'), "--bind", "${net}0.3", "--port", "27025", "--stun", "${net}9.1:3478,${net}9.2:3478,${net}9.3:3478",
                       "--code", $rcode.Trim(), "--out", ('"' + (Join-Path $dst "robot.txt") + '"'))
            if ($Meet -ne "real") { $rargs += @("--meet", $meetB) }
            foreach ($word in ($Robot -split " " | Where-Object { $_ -ne "" })) {
                $k, $v = $word -split "=", 2
                $rargs += "--$k"
                if ($null -ne $v) { $rargs += $v }
            }
            $rp = Start-Process -FilePath python -ArgumentList $rargs -WindowStyle Hidden -PassThru
            $helpers += $rp.Id
            $joinedOnce = $true
            "the stand-in for the friend's game: process $($rp.Id)"
        }
    } elseif (-not $joinedOnce -and $hostReady -and $t -ge $JoinAfter) {
        $jp = Start-Game $joinDir $jv
        $started += $jp.Id
        $joinStart = Get-Date
        $joinedOnce = $true
        "joining copy: process $($jp.Id)"
    }
    if ($jp -and -not $jp.HasExited -and $JoinSeconds -gt 0 -and ((Get-Date) - $joinStart).TotalSeconds -ge $JoinSeconds -and ($againDone -eq $false -or $Again -le 0)) {
        Stop-Process -Id $jp.Id -Force
        "joining copy stopped after {0:N0} s of its own" -f $JoinSeconds
        $JoinSeconds = 0
        $joinStopped = $true
    }
    if (-not $againDone -and $t -ge $Again) {
        $againDone = $true
        if ($jp -and -not $jp.HasExited) { Stop-Process -Id $jp.Id -Force; Start-Sleep -Milliseconds 300 }
        if ($AgainVars -ne "") {
            $jv = Vars $AgainVars $jv
            foreach ($k in @($jv.Keys)) { if ($jv[$k] -eq "") { $jv.Remove($k) } }
        }
        $jp = Start-Game $joinDir $jv
        $started += $jp.Id
        $joinStart = Get-Date
        "a new joining copy: process $($jp.Id)"
    }
    if ($jp -and $jp.HasExited -and $joinGone -eq $null -and -not $joinStopped) { $joinGone = $t; "the joining copy exited by itself after {0:N1} s, code {1}" -f $t, $jp.ExitCode }
    if ($todo.Count -gt 0 -and $t -ge $todo[0]) {
        Send-Cmd $hostDir "CAPTURE"
        if ($jp -and -not $jp.HasExited) { Send-Cmd $joinDir "CAPTURE" }
        $tag = "{0:000}" -f [int]$todo[0]
        python (Join-Path $PSScriptRoot "winshot.py") (Join-Path $dst ("host_window_" + $tag + ".png")) 0 $hp.Id | Out-Null
        if ($jp -and -not $jp.HasExited) { python (Join-Path $PSScriptRoot "winshot.py") (Join-Path $dst ("join_window_" + $tag + ".png")) 0 $jp.Id | Out-Null }
        if ($todo.Count -gt 1) { $todo = $todo[1..($todo.Count - 1)] } else { $todo = @() }
    }
    Start-Sleep -Milliseconds 250
}
Start-Sleep -Milliseconds 800
foreach ($id in $started) {
    $g = Get-Process -Id $id -ErrorAction SilentlyContinue
    if ($g -and $g.ProcessName -eq "Suffering2") { Stop-Process -Id $id -Force }
}
foreach ($id in $helpers) {   # the routers and the meeting point of this test
    $g = Get-Process -Id $id -ErrorAction SilentlyContinue
    if ($g -and $g.ProcessName -like "python*") { Stop-Process -Id $id -Force }
}
if ($plays) { "this run says nothing: it was cut short" }
elseif ($hostGone -eq $null) { "stopped after $Seconds s (the host's game was still running: good)" }
elseif ($hostAsked) { "the host's game ended when it was asked to" }
elseif ($hostKilled) { "the host's game was stopped by the test, as planned" }
Start-Sleep -Milliseconds 800

function Collect($dir, $before, $side) {
    $logdir = Join-Path $dir "logs"
    $new = @(Get-ChildItem $logdir -File -ErrorAction SilentlyContinue | Where-Object { $before -notcontains $_.Name })
    $logs = @($new | Where-Object { $_.Name -like "*.log" -and $_.Name -notlike "*detail*" } | Sort-Object LastWriteTime)
    $i = 0
    foreach ($log in $logs) {
        $i++
        $tag = if ($logs.Count -gt 1) { $side + $i } else { $side }
        Copy-Item $log.FullName (Join-Path $dst ($tag + "_log.txt")) -Force
        $pics = Join-Path $logdir ($log.BaseName + "_pictures")
        if (Test-Path $pics) {
            Get-ChildItem $pics -File | Where-Object { $_.Name -like "mark_*" -or $_.Name -like "*_p2.jpg" } | ForEach-Object { Copy-Item $_.FullName (Join-Path $dst ($tag + "_" + $_.Name)) -Force }
        }
    }
    $detail = $new | Where-Object { $_.Name -like "*detail*" } | Sort-Object LastWriteTime | Select-Object -Last 1
    if ($detail) { Copy-Item $detail.FullName (Join-Path $dst ($side + "_detail.log.gz")) -Force }
    foreach ($c in Get-ChildItem (Join-Path $dir "cap") -Directory -ErrorAction SilentlyContinue) {
        $f = Join-Path $c.FullName "final.bmp"
        if (Test-Path $f) { Copy-Item $f (Join-Path $dst ($side + "_" + $c.Name + ".bmp")) -Force }
    }
    Copy-Item (Join-Path $dir "settings.toml") (Join-Path $dst ($side + "_settings_after.toml")) -Force -ErrorAction SilentlyContinue
    Set-Content (Join-Path $dir "pad_script.txt") ""
    Set-Content (Join-Path $dir "pad_script2.txt") ""
    $line = "{0}: no log" -f $side
    foreach ($log in $logs) {
        $text = Get-Content $log.FullName
        $n = { param($p) @($text | Select-String -Pattern $p).Count }
        $line = "{0}: exc {1} | freeze {2} | err {3} | heap {4} | P2 made {5} | joined {6} | left {7} | first picture {8}" -f $side,
            (& $n "exception C0000005|unhandled exception"), (& $n "freeze report: no frame"), (@($text | Select-String -Pattern "\[error\]|game assert|guest trap" | Where-Object { $_.Line -notmatch "priority watch" }).Count), (& $n "heap guard: frame|heap record: frame"),
            (& $n "coop: spawning a second object"), (& $n "coop: .* joined from|coop: joining "), (& $n "the joined player .* left|coop: left "), (& $n "the first picture is in")
        $line
        Add-Content (Join-Path $dst "summary.txt") $line
    }
    if (-not $logs.Count) { $line; Add-Content (Join-Path $dst "summary.txt") $line }
}
Collect $hostDir $hostBefore "host"
Collect $joinDir $joinBefore "join"
if ($routers -and (Test-Path (Join-Path $dst "natsim.txt"))) {
    $nat = Get-Content (Join-Path $dst "natsim.txt")
    $line = "routers: " + ((@($nat | Select-String -Pattern "so far: ") | Select-Object -Last 1) -replace "^.*so far: ", "")
    $line
    Add-Content (Join-Path $dst "summary.txt") $line
}
"saved to $dst"
