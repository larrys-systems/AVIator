# Tests AVIator, builds AVIator.asi and puts it beside ViceHook.dll. Needs g++, for example from MSYS2 (ucrt64).
#   -Mods <folder>   where ViceHook.dll is. Default: the folder this repository is in
#   -TestOnly        only the tests, and whether the plugin compiles. Needs no ViceHook.dll
# The game doesn't have to be closed: pressing Insert in it reloads ViceHook's plugins.
param([string]$Mods, [switch]$TestOnly)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot
if (-not $Mods) { $Mods = Split-Path $root }
if (-not $TestOnly -and -not (Test-Path "$Mods\ViceHook.dll")) {
    throw "no ViceHook.dll in ${Mods}: say where it is with -Mods, or use -TestOnly"
}
$temp = Join-Path $env:TEMP "aviator-$PID"
New-Item -ItemType Directory -Force $temp | Out-Null

# Runs the jobs five at a time and returns the names of those that failed. A job has to end with "PASSED <name>".
function Invoke-Parallel([string[]]$Names, [scriptblock]$Script) {
    $jobs = @()
    foreach ($name in $Names) {
        while (@($jobs | Where-Object State -eq 'Running').Count -ge 5) { Start-Sleep -Milliseconds 200 }
        $jobs += Start-Job -Name $name -ScriptBlock $Script -ArgumentList $root, $temp, $name
    }
    foreach ($job in $jobs) {
        $out = @($job | Wait-Job | Receive-Job -ErrorAction Continue)
        $out | Out-Host
        if ($out -notcontains "PASSED $($job.Name)") { $job.Name }
    }
    $jobs | Remove-Job
}

try {
    $tests = Get-ChildItem "$root\tests\*_test.cpp" | ForEach-Object BaseName
    $failed = Invoke-Parallel $tests {
        param($root, $temp, $name)
        g++ -std=c++20 -O2 -Wall -Wextra -Werror -I "$root\src" -static -o "$temp\$name.exe" "$root\tests\$name.cpp"
        if ($LASTEXITCODE) { "FAILED $name did not build"; return }
        & "$temp\$name.exe"
        if ($LASTEXITCODE) { "FAILED $name" } else { "PASSED $name" }
    }
    if ($failed) { throw "nothing was installed, these tests failed: $($failed -join ', ')" }

    $sources = Get-ChildItem "$root\src" -Recurse -Filter *.cpp | ForEach-Object { $_.FullName.Substring($root.Length + 5) }
    $failed = Invoke-Parallel $sources {
        param($root, $temp, $name)
        $object = "$temp\" + ($name -replace '[\\/]', '_') + '.o'
        g++ -std=c++20 -O2 -Wall -Wextra -Wshadow -Werror -I "$root\src" -c -o $object "$root\src\$name"
        if ($LASTEXITCODE) { "FAILED $name" } else { "PASSED $name" }
    }
    if ($failed) { throw "the plugin did not compile: $($failed -join ', ')" }
    if ($TestOnly) { 'All tests passed'; return }

    g++ -shared -static -s -o "$Mods\AVIator.asi" (Get-ChildItem "$temp\*.o").FullName "$Mods\ViceHook.dll" -lwinmm
    if ($LASTEXITCODE) { throw 'the plugin did not link' }
    "Installed $Mods\AVIator.asi"
} finally {
    Remove-Item -Recurse -Force $temp
}
