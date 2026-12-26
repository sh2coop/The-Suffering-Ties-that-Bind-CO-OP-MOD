# Tests: which of the programs of out\hold_while.txt runs (one a line: an exe's name, or a part of a path): the tests
# give way to them, because somebody is playing on this PC (tools\memwait.py waits before a start, this is for a run
# that is going on). Find-Player gives its name, or nothing.
$holdList = @(Get-Content (Join-Path $PSScriptRoot "..\out\hold_while.txt") -ErrorAction SilentlyContinue | ForEach-Object { $_.Trim() } | Where-Object { $_ })
function Find-Player {
    foreach ($n in $holdList) {
        if ($n -like "*\*") { $g = Get-Process -Name "*Suffering*" -ErrorAction SilentlyContinue | Where-Object { $_.Path -like ("*" + $n + "*") } | Select-Object -First 1 }
        else { $g = Get-Process -Name ($n -replace "\.exe$", "") -ErrorAction SilentlyContinue | Select-Object -First 1 }
        if ($g) { return $g.ProcessName }
    }
}
