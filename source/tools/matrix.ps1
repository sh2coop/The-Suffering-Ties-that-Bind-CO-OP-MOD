# A list of different hidden test games, several at a time, from the hunt folder (out\hunt, as tools\huntpar.ps1):
# each case has its own level, pad scripts, variables, save and length.
#   powershell -File tools\matrix.ps1 -Cases cases.txt -Name gun [-AtOnce 5] [-Refresh] [-Only "t01,t02"]
# A case is one line of the cases file, fields parted by "|" (# lines are comments):
#   name | level | seconds | script for controller 1 | script for controller 2 | variables "A=1;B=2" | save folder
# (scripts are paths from the project folder, empty for none; inside a variable's value use "," and "~" where the
# game wants "|": the "~" is turned into "|"; "{proj}" becomes the project's folder, for a file a variable names;
# the save, when named, is the only one in that game's save tree, taken from the build tree's, so that "load the
# newest" loads it.)
# Each case's log goes to runs\<Name>_<case>\log.txt with its detail record beside it; a summary line per case is
# printed and written to runs\<Name>_summary.txt. Like the other runners it never touches a game it did not start,
# and it leaves no pad script behind.
param(
    [Parameter(Mandatory = $true)][string]$Cases,
    [string]$Name = "mx",
    [int]$AtOnce = 5,
    [string]$Only = "",
    [switch]$Refresh,
    [int]$Width = 1280,
    [int]$Height = 720,
    [int]$FpsCap = 60,  # the frame-rate cap of every case
    [string]$Priority = "BelowNormal",  # "Normal" for short menu checks while other programs keep every core busy
    [string]$More = ""  # more lines for the games' settings.toml: "coop = 1;invert_pitch = 1"
)
$proj = Split-Path -Parent $PSScriptRoot
$rel = Join-Path $proj "out\build\release"
$hunt = Join-Path $proj "out\hunt"
$pairs = Join-Path $proj "out\pair"   # (the online tests' games, tools\pair.ps1: every lane's folder begins so; they are left alone)
foreach ($g in Get-Process Suffering2 -ErrorAction SilentlyContinue) {
    $path = try { $g.Path } catch { "" }
    if ($path -and $path.StartsWith($hunt + "\", [StringComparison]::OrdinalIgnoreCase)) { Stop-Process -Id $g.Id -Force }
    elseif ($path -and ($path.StartsWith($rel, [StringComparison]::OrdinalIgnoreCase) -or $path.StartsWith($pairs, [StringComparison]::OrdinalIgnoreCase))) { }
    else { "The game is running and no test started it (process $($g.Id)): nothing is run."; exit 3 }
}
New-Item -ItemType Directory -Force $hunt | Out-Null
$exe = Join-Path $hunt "Suffering2.exe"
if ($Refresh -or -not (Test-Path $exe)) {
    foreach ($f in "Suffering2.exe", "Suffering2.dll", "Suffering2.pdb", "sdk_dir.txt") {
        if (Test-Path (Join-Path $rel $f)) { Copy-Item (Join-Path $rel $f) (Join-Path $hunt $f) -Force }
    }
    "the hunt's copy of the game is taken from the build tree"
}
(Get-Item (Join-Path $hunt "Suffering2.dll")).LastWriteTime = (Get-Item $exe).LastWriteTime.AddSeconds(1)
foreach ($d in "assets", "textures", "sound", "characters", "skins", "compiler") {
    $to = Join-Path $hunt $d
    if (-not (Test-Path $to) -and (Test-Path (Join-Path $rel $d))) { cmd /c mklink /J "$to" (Join-Path $rel $d) | Out-Null }
}
if (-not (Test-Path (Join-Path $hunt "shader_cache"))) { Copy-Item (Join-Path $rel "shader_cache") (Join-Path $hunt "shader_cache") -Recurse -Force }
Set-Content (Join-Path $hunt "pad_script.txt") ""
Set-Content (Join-Path $hunt "pad_script2.txt") ""
Set-Content (Join-Path $hunt "cmd") ""
Set-Content (Join-Path $hunt "settings.toml") @("display_mode = 'windowed'", "width = $Width", "height = $Height", "vsync = false", "fps_cap = $FpsCap" + @($More -split ";" | Where-Object { $_ -ne "" }))
$logdir = Join-Path $hunt "logs"
New-Item -ItemType Directory -Force $logdir | Out-Null

$want = @($Only -split "," | Where-Object { $_ -ne "" })
$list = @()
foreach ($line in Get-Content $Cases) {
    if ($line -match "^\s*#" -or $line.Trim() -eq "") { continue }
    $f = @($line -split "\|" | ForEach-Object { $_.Trim() })
    while ($f.Count -lt 7) { $f += "" }
    if ($want.Count -and $want -notcontains $f[0]) { continue }
    $list += , $f
}
"$($list.Count) cases, $AtOnce at a time"
$summary = Join-Path $proj ("runs\" + $Name + "_summary.txt")
Set-Content $summary ""
$slots = @{}   # slot number (the game's --instance) -> what runs there
$next = 0
function Start-Case($slot, $f) {
    $h = Join-Path $hunt ("hdd" + $slot)
    if (-not (Test-Path $h)) { Copy-Item (Join-Path $rel "hdd") $h -Recurse -Force }
    if ($f[6] -ne "") {   # the one save of this case
        $saves = Join-Path $h "E\UDATA\4d57002c"
        Get-ChildItem $saves -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch "^1B2E" } | Remove-Item -Recurse -Force
        Copy-Item (Join-Path $rel ("hdd\E\UDATA\4d57002c\" + $f[6])) (Join-Path $saves $f[6]) -Recurse -Force
    }
    $s1 = "mx_" + $slot + "_1.txt"; $s2 = "mx_" + $slot + "_2.txt"
    if ($f[3] -ne "") { Copy-Item (Join-Path $proj $f[3]) (Join-Path $hunt $s1) -Force } else { Set-Content (Join-Path $hunt $s1) "" }
    if ($f[4] -ne "") { Copy-Item (Join-Path $proj $f[4]) (Join-Path $hunt $s2) -Force } else { Set-Content (Join-Path $hunt $s2) "" }
    $set = @("S2_PAD_SCRIPT", "S2_PAD_SCRIPT2", "S2_LEVEL", "XBE_TEST_HIDDEN")
    $env:S2_PAD_SCRIPT = $s1; $env:S2_PAD_SCRIPT2 = $s2; $env:S2_LEVEL = $f[1]; $env:XBE_TEST_HIDDEN = "1"
    foreach ($pair in ($f[5] -split ";" | Where-Object { $_ -match "=" })) {
        $k, $v = $pair -split "=", 2
        Set-Item -Path ("Env:" + $k.Trim()) -Value (($v.Trim() -replace "~", "|").Replace("{proj}", $proj))
        $set += $k.Trim()
    }
    $before = @(Get-ChildItem $logdir -File -Filter ("*-" + $slot + "_*") -ErrorAction SilentlyContinue | ForEach-Object Name)
    $p = Start-Process -FilePath $exe -ArgumentList "--instance $slot" -WorkingDirectory $hunt -PassThru
    try { $p.PriorityClass = $Priority } catch {}
    foreach ($k in $set) { Remove-Item ("Env:" + $k) -ErrorAction SilentlyContinue }
    return @{ proc = $p; case = $f; start = Get-Date; before = $before; gone = $null }
}
function End-Case($slot, $r) {
    $f = $r.case
    if (-not $r.proc.HasExited) { Stop-Process -Id $r.proc.Id -Force }
    Start-Sleep -Milliseconds 700
    $dst = Join-Path $proj ("runs\" + $Name + "_" + $f[0])
    New-Item -ItemType Directory -Force $dst | Out-Null
    $new = @(Get-ChildItem $logdir -File -Filter ("*-" + $slot + "_*") -ErrorAction SilentlyContinue | Where-Object { $r.before -notcontains $_.Name })
    $log = $new | Where-Object { $_.Name -like "*.log" -and $_.Name -notlike "*detail*" } | Sort-Object LastWriteTime | Select-Object -Last 1
    $detail = $new | Where-Object { $_.Name -like "*detail*" } | Sort-Object LastWriteTime | Select-Object -Last 1
    $state = if ($r.gone -ne $null) { "EXITED at {0:N0} s" -f $r.gone } else { "ran" }
    $line = "{0}: {1} | no log" -f $f[0], $state
    if ($log) {
        Copy-Item $log.FullName (Join-Path $dst "log.txt") -Force
        if ($detail) { Copy-Item $detail.FullName (Join-Path $dst "detail.log.gz") -Force }
        # the full-size pictures a test asked for (S2_TEST_MARK): the game keeps only the newest sessions' pictures
        $pics = Join-Path $logdir ($log.BaseName + "_pictures")
        if (Test-Path $pics) { Get-ChildItem $pics -File -Filter "mark_*" | Copy-Item -Destination $dst -Force }
        $text = Get-Content $log.FullName
        $n = { param($p) @($text | Select-String -Pattern $p).Count }
        $line = "{0}: {1} | exc {2} | freeze {3} | err {4} | heap {5} | seat on {6} off {7} | one view {8} | P2 made {9} | mounts {10}" -f $f[0], $state,
            (& $n "exception C0000005|unhandled exception"), (& $n "freeze report: no frame"), (& $n "\[error\]|game assert|guest trap"), (& $n "heap guard: frame|heap record: frame"),
            (& $n "the driver's view is on"), (& $n "the driver's view is off"), (& $n "coop: one view because"), (& $n "coop: spawning a second object"), (& $n "is on a mount|gets on|mounted")
    }
    Remove-Item (Join-Path $hunt ("mx_" + $slot + "_1.txt")), (Join-Path $hunt ("mx_" + $slot + "_2.txt")) -ErrorAction SilentlyContinue
    $line
    Add-Content $summary $line
}
# (no game is started while one of the programs of out\hold_while.txt runs, and the running ones are ended: the cases they
# played are played again)
. (Join-Path $PSScriptRoot "giveway.ps1")
$looked = Get-Date
while ($next -lt $list.Count -or $slots.Count) {
    if (((Get-Date) - $looked).TotalSeconds -ge 2) {
        $looked = Get-Date
        if (Find-Player) {
            foreach ($s in @($slots.Keys)) { $list += , $slots[$s].case; if (-not $slots[$s].proc.HasExited) { Stop-Process -Id $slots[$s].proc.Id -Force }; $slots.Remove($s) }
            "given way: $(Find-Player) runs"
            while (Find-Player) { Start-Sleep -Seconds 15 }
            Start-Sleep -Seconds 30
            "goes on"
        }
    }
    for ($slot = 2; $slot -le $AtOnce + 1; $slot++) {
        if ($slots.ContainsKey($slot)) {
            $r = $slots[$slot]
            $age = ((Get-Date) - $r.start).TotalSeconds
            if ($r.proc.HasExited -and $r.gone -eq $null) { $r.gone = $age }
            if ($r.proc.HasExited -or $age -ge [int]$r.case[2]) { End-Case $slot $r; $slots.Remove($slot) }
        }
        if (-not $slots.ContainsKey($slot) -and $next -lt $list.Count) {
            $slots[$slot] = Start-Case $slot $list[$next]
            $next++
            Start-Sleep -Milliseconds 400
        }
    }
    Start-Sleep -Milliseconds 300
}
"done: $summary"
