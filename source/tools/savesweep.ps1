# Loads every saved game of a folder of saves, one hidden test game each, and reports: the level it came up in, did
# Player 2 come in, errors, and a picture near the end (runs\<Name>_<save>).
#   powershell -File tools\savesweep.ps1 -From "<a folder of saves: ...\hdd\E\UDATA\4d57002c>" [-Name sweep] [-Seconds 70]
#       [-More "hd_textures = 3;p1_character = 2"] [-Vars "S2_COOP=1"] [-FpsCap 60] [-Width 1920] [-Height 800]
# The test tree's own saves are moved aside for the sweep and put back after it. The saves in -From are only read.
param(
    [Parameter(Mandatory = $true)][string]$From,
    [string]$Name = "sweep",
    [int]$Seconds = 70,
    [string]$More = "coop = 1",
    [string]$Vars = "S2_COOP=1",
    [int]$FpsCap = 60,
    [int]$Width = 1920,
    [int]$Height = 800,
    [string]$Script = "scripts\load_newest.txt",   # Player 1's pad script: it has to load the newest save
    [string]$Script2 = "",
    [string]$Only = ""
)
$proj = Split-Path -Parent $PSScriptRoot
$tree = Join-Path $proj "out\build\release\hdd\E\UDATA\4d57002c"
$aside = Join-Path $proj "out\build\release\hdd\E\UDATA\saves moved aside by savesweep"
if ((Test-Path $aside) -and @(Get-ChildItem $aside -Directory | Where-Object { $_.Name -notmatch "^used_" }).Count) {
    "saves of an earlier sweep are still moved aside ($aside): put them back first"; exit 2
}
New-Item -ItemType Directory -Force $aside | Out-Null
Get-ChildItem $tree -Directory | ForEach-Object { Move-Item $_.FullName (Join-Path $aside $_.Name) }
$settings = "1B2E83C37603"   # the game's own settings, not a game save: it goes along with each
try {
    $saves = @(Get-ChildItem $From -Directory | Where-Object { $_.Name -ne $settings } | Sort-Object Name)
    if ($Only -ne "") { $saves = @($saves | Where-Object { $Only -split "," -contains $_.Name }) }
    foreach ($s in $saves) {
        Get-ChildItem $tree -Directory | ForEach-Object { Move-Item $_.FullName (Join-Path $aside ("used_" + [guid]::NewGuid().ToString("N").Substring(0, 6) + "_" + $_.Name)) }
        if (Test-Path (Join-Path $From $settings)) { Copy-Item (Join-Path $From $settings) (Join-Path $tree $settings) -Recurse }
        Copy-Item $s.FullName (Join-Path $tree $s.Name) -Recurse
        (Get-Item (Join-Path $tree $s.Name)).LastWriteTime = Get-Date   # the newest: the one "load the newest" loads
        $run = $Name + "_" + $s.Name
        $cap = [string]($Seconds - 6)
        $a = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $PSScriptRoot "run.ps1"), "-Seconds", $Seconds, "-Level", "03_Streets_South\03b_Streets",
            "-Script", (Join-Path $proj $Script), "-Vars", ($Vars + ";XBE_TEST_HIDDEN=1"), "-More", $More, "-Captures", $cap, "-Name", $run,
            "-Width", $Width, "-Height", $Height, "-FpsCap", $FpsCap, "-Tail", "0")
        if ($Script2 -ne "") { $a += @("-Script2", $Script2) }
        $out = & powershell @a 2>$null
        if ($LASTEXITCODE -eq 3) { "the game is running and no test started it: the sweep stops"; break }
        $log = Join-Path $proj ("runs\" + $run + "\log.txt")
        if (-not (Test-Path $log)) { "{0}: made no log" -f $s.Name; continue }
        $text = Get-Content $log
        $ended = if ($out -match "still running") { "ran" } else { "ENDED EARLY" }
        $levels = @($text | Where-Object { $_ -match 'open d:.*\\([^\\]+)\.lvl$' } | ForEach-Object { $matches[1] } | Select-Object -Unique)
        $p2 = @($text | Where-Object { $_ -match "coop: spawning a second object" }).Count
        $errors = @($text | Where-Object { $_ -match "\[error\]|game assert|guest trap|exception C|freeze report: no frame" -and $_ -notmatch "priority watch" }).Count
        $last = $text | Where-Object { $_ -match "state: Player 1" } | Select-Object -Last 1
        $state = if ($last) { ([string]$last) -replace '^.*state: ', '' } else { "no state line" }
        "{0}: {1}, levels {2}, Player 2 made {3}x, errors {4} | {5}" -f $s.Name, $ended, ($levels -join " > "), $p2, $errors, $state
    }
}
finally {
    Get-ChildItem $tree -Directory | ForEach-Object { Move-Item $_.FullName (Join-Path $aside ("used_" + [guid]::NewGuid().ToString("N").Substring(0, 6) + "_" + $_.Name)) }
    Get-ChildItem $aside -Directory | Where-Object { $_.Name -notmatch "^used_" } | ForEach-Object { Move-Item $_.FullName (Join-Path $tree $_.Name) }
    "the test tree's own saves are back; the copies the sweep used are in: $aside (to be cleared by hand)"
}
