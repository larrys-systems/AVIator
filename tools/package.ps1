# Packs AVIator.asi and what it needs into dist\AVIator-<version>.zip. Run build.ps1 first.
# Settings, pictures and sounds come from the last commit, so your own settings never end up in it.
#   -Mods <folder>   where build.ps1 put AVIator.asi. Default: the folder this repository is in
param([string]$Mods)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot
if (-not $Mods) { $Mods = Split-Path $root }
$asi = "$Mods\AVIator.asi"

if ((Get-Content "$root\src\version.h" -Raw) -notmatch 'kVersion\[\] = "([\d.]+)"') { throw 'no version in src\version.h' }
$version = $Matches[1]
if (-not [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($asi)).Contains($version)) {
    throw "$asi isn't version ${version}: run build.ps1"
}

$zip = "$root\dist\AVIator-$version.zip"
New-Item -ItemType Directory -Force "$root\dist" | Out-Null
$files = @('AVIator.ini', 'images', 'sounds', 'README.md', 'CHANGELOG.md', 'THIRD_PARTY.md')
if (git -C $root ls-files LICENSE) { $files += 'LICENSE' }
git -C $root archive --format=zip --prefix=AVIator/ -o $zip HEAD $files
if ($LASTEXITCODE) { throw 'git archive failed' }
Compress-Archive -Path $asi -DestinationPath $zip -Update
"Packed $zip"
