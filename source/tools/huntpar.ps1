# Several hidden test games at once, from a folder of their own (out\hunt), so that many tries of something rare
# take minutes and the build tree stays free for building meanwhile.
#   powershell -File tools\huntpar.ps1 -Copies 4 -Seconds 60 -Name rec -Script scripts\audit_load_transform.txt -Vars "S2_COOP=1;S2_HEAP_RECORD=1"
# out\hunt holds a copy of the built game (taken again only with -Refresh), links to the
# build tree's game data, and a save tree for each copy (hdd2, hdd3, ...: the runtime's --instance N). All copies
# play the same pad script with the same settings. Each copy's log goes to runs\<Name>_<copy>\log.txt; crash
# reports stay in out\hunt\CrashDumps.
# Like tools\run.ps1 it never touches a game it did not start: if the game runs from anywhere else, nothing is done.
param(
    [int]$Copies = 4,
    [int]$Seconds = 60,
    [string]$Name = "par",
    [string]$Script = "",
    [string]$Script2 = "",
    [string]$Level = "03_Streets_South\03b_Streets",
    [string]$Levels = "",   # a level for each copy, ";" between them (fewer than copies: taken round again); empty: -Level for all
    [string]$Vars = "",
    [int]$Width = 1920,
    [int]$Height = 800,
    [string]$OnlySave = "23D3CB02DF04",   # the one save each copy's tree keeps (a copied tree has new folder times, and "the newest save" is another one there); empty: all
    [int]$FpsCap = 60,   # the frame-rate cap of every copy
    [switch]$Refresh
)
$proj = Split-Path -Parent $PSScriptRoot
$rel = Join-Path $proj "out\build\release"
$hunt = Join-Path $proj "out\hunt"
foreach ($g in Get-Process Suffering2 -ErrorAction SilentlyContinue) {
    $path = try { $g.Path } catch { "" }
    if ($path -and $path.StartsWith($hunt, [StringComparison]::OrdinalIgnoreCase)) { Stop-Process -Id $g.Id -Force }
    elseif ($path -and $path.StartsWith($rel, [StringComparison]::OrdinalIgnoreCase)) { }   # a test of tools\run.ps1 in the build tree: left alone
    else { "The game is running and this hunt did not start it (process $($g.Id)): no hunt."; exit 3 }
}
Start-Sleep -Milliseconds 300
New-Item -ItemType Directory -Force $hunt | Out-Null
$exe = Join-Path $hunt "Suffering2.exe"
$built = Get-Item (Join-Path $rel "Suffering2.exe")
if ($Refresh -or -not (Test-Path $exe)) {   # (never by itself: a hunt that is under way keeps the build it began with)
    foreach ($f in "Suffering2.exe", "Suffering2.dll", "Suffering2.pdb", "sdk_dir.txt") {
        if (Test-Path (Join-Path $rel $f)) { Copy-Item (Join-Path $rel $f) (Join-Path $hunt $f) -Force }
    }
    "the hunt's copy of the game is taken from the build tree"
}
# (the runtime rebuilds the DLL when the exe is newer: here the DLL is always the right one)
$dll = Get-Item (Join-Path $hunt "Suffering2.dll")
$dll.LastWriteTime = (Get-Item $exe).LastWriteTime.AddSeconds(1)
foreach ($d in "assets", "textures", "sound", "characters", "skins", "compiler") {
    $to = Join-Path $hunt $d
    if (-not (Test-Path $to) -and (Test-Path (Join-Path $rel $d))) { cmd /c mklink /J "$to" (Join-Path $rel $d) | Out-Null }
}
if (-not (Test-Path (Join-Path $hunt "shader_cache"))) { Copy-Item (Join-Path $rel "shader_cache") (Join-Path $hunt "shader_cache") -Recurse -Force }
for ($i = 2; $i -le $Copies + 1; $i++) {
    $h = Join-Path $hunt ("hdd" + $i)
    if ($Refresh -and (Test-Path $h)) { Remove-Item $h -Recurse -Force }
    if (-not (Test-Path $h)) { Copy-Item (Join-Path $rel "hdd") $h -Recurse -Force }
    if ($OnlySave -ne "") {
        $saves = Join-Path $h "E\UDATA\4d57002c"
        if (Test-Path (Join-Path $saves $OnlySave)) {
            Get-ChildItem $saves -Directory | Where-Object { $_.Name -ne $OnlySave } | Remove-Item -Recurse -Force
        }
    }
}
if ($Script -ne "") { Copy-Item $Script (Join-Path $hunt "pad_script.txt") -Force } else { Set-Content (Join-Path $hunt "pad_script.txt") "" }
if ($Script2 -ne "") { Copy-Item $Script2 (Join-Path $hunt "pad_script2.txt") -Force } else { Set-Content (Join-Path $hunt "pad_script2.txt") "" }
Set-Content (Join-Path $hunt "cmd") ""
Set-Content (Join-Path $hunt "settings.toml") @("display_mode = 'windowed'", "width = $Width", "height = $Height", "vsync = false", "fps_cap = $FpsCap")
$logdir = Join-Path $hunt "logs"
New-Item -ItemType Directory -Force $logdir | Out-Null
$logsBefore = @(Get-ChildItem $logdir -File -Filter "*.log" -ErrorAction SilentlyContinue | ForEach-Object Name)
$env:XBE_TEST_HIDDEN = "1"
$env:S2_LEVEL = $Level
foreach ($pair in ($Vars -split ";" | Where-Object { $_ -match "=" })) {
    $k, $v = $pair -split "=", 2
    Set-Item -Path ("Env:" + $k) -Value $v
}
$procs = @()
$each = @($Levels -split ";" | Where-Object { $_ -ne "" })
for ($i = 2; $i -le $Copies + 1; $i++) {
    if ($each.Count) { $env:S2_LEVEL = $each[($i - 2) % $each.Count] }
    $p = Start-Process -FilePath $exe -ArgumentList "--instance $i" -WorkingDirectory $hunt -PassThru
    try { $p.PriorityClass = "BelowNormal" } catch {}
    $procs += $p
    Start-Sleep -Milliseconds 400
}
Remove-Item Env:XBE_TEST_HIDDEN -ErrorAction SilentlyContinue
$start = Get-Date
$gone = @{}
while (((Get-Date) - $start).TotalSeconds -lt $Seconds) {
    for ($k = 0; $k -lt $procs.Count; $k++) {
        if ($procs[$k].HasExited -and -not $gone.ContainsKey($k)) { $gone[$k] = ((Get-Date) - $start).TotalSeconds }
    }
    if ($gone.Count -eq $procs.Count) { break }
    Start-Sleep -Milliseconds 250
}
foreach ($p in $procs) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
Start-Sleep -Milliseconds 800
for ($k = 0; $k -lt $procs.Count; $k++) {
    $i = $k + 2
    $dst = Join-Path $proj ("runs\" + $Name + "_" + $i)
    New-Item -ItemType Directory -Force $dst | Out-Null
    $log = Get-ChildItem $logdir -File -Filter ("*-" + $i + "_*.log") -ErrorAction SilentlyContinue | Where-Object { $logsBefore -notcontains $_.Name } | Sort-Object LastWriteTime | Select-Object -Last 1
    $state = if ($gone.ContainsKey($k)) { "EXITED after {0:N1} s" -f $gone[$k] } else { "ran $Seconds s" }
    if ($log) {
        Copy-Item $log.FullName (Join-Path $dst "log.txt") -Force
        $text = Get-Content $log.FullName
        $found = @($text | Select-String -Pattern "heap record: frame|heap guard: frame").Count
        $exc = @($text | Select-String -Pattern "exception C0000005").Count
        $freeze = @($text | Select-String -Pattern "freeze report: no frame").Count
        # two threads in the rumble list's code at once (src\game\threadrace.cpp), and the gate's "goes ahead" lines
        $overlap = @($text | Select-String -Pattern "threads: two threads are in").Count
        $ahead = @($text | Select-String -Pattern "gate: thread .* goes ahead").Count
        $where = if ($each.Count) { " | " + ($each[($i - 2) % $each.Count] -split "\\")[-1] } else { "" }
        # (errors of any kind, the slowest stretch of frames, and whether Player 2 came in: for a survey of levels)
        $errors = @($text | Select-String -Pattern "\[error\]|game assert|guest trap").Count
        $slow = @($text | Select-String -Pattern "pace: \d+ frames in" | ForEach-Object { if ($_.Line -match "\(([0-9.]+) a second\)") { [double]$matches[1] } } | Select-Object -Skip 1 | Sort-Object | Select-Object -First 1)
        $second = @($text | Select-String -Pattern "coop: spawning a second object").Count
        "{0}_{1}: {2} | findings {3} | exceptions {4} | freezes {5} | overlaps {6} | ahead {7} | errors {8} | slowest 10 s {9} fps | P2 {10}{11}" -f $Name, $i, $state, $found, $exc, $freeze, $overlap, $ahead, $errors, $(if ($slow.Count) { $slow[0] } else { "-" }), $second, $where
    } else { "{0}_{1}: {2} | no log" -f $Name, $i, $state }
}
