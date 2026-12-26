# Everything a Mac needs to build the game, in one file to copy there: dist\BigSplashGolf-for-mac.tar
# (about 40 GB, nearly all of it Content/, which isn't in git). The working copy as it is now, changes
# not committed included; no courses, settings, caches or builds. See MAC.md.
#
#   powershell -ExecutionPolicy Bypass -File unreal\pack_for_mac.ps1 [-NoContent]
#
#   -NoContent: without the Content folders (under 1 GB), to send code changes to a Mac that has them
#
# Content holds paid and licensed art (Fab, Megascans): for a Mac of yours, never for players.
param([switch]$NoContent)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$dist = Join-Path $Root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$out = Join-Path $dist $(if ($NoContent) { 'BigSplashGolf-for-mac-code.tar' } else { 'BigSplashGolf-for-mac.tar' })

$g = 'unreal/OpenTeeGolf'
$skip = @("$g/Binaries", "$g/Intermediate", "$g/DerivedDataCache", "$g/Saved", "$g/Saved_*", "$g/Release", "$g/Release-*",
  "$g/Plugins/*/Binaries", "$g/Plugins/*/Intermediate", "$g/Plugins/CarPackFab", 'unreal/Saved', 'unreal/retired_course_packs',
  'unreal/tests/physics/build', 'unreal/__pycache__')
if ($NoContent) { $skip += "$g/Content", "$g/Plugins/*/Content" }
$opts = $skip | ForEach-Object { '--exclude'; $_ }

# (Windows' own tar, not Git's: see make_release.ps1)
& (Join-Path $env:SystemRoot 'System32\tar.exe') -c -f $out @opts -C $Root package.json package-lock.json server.js mcp-stdio.js `
  LICENSE NOTICE.md README.md lib public scripts vendor unreal
if ($LASTEXITCODE -ne 0) { throw "Packing failed ($LASTEXITCODE)" }
Write-Host "Built $out ($([math]::Round((Get-Item $out).Length / 1GB, 2)) GB)"
