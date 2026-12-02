# Builds only the game module (mgtt_game.dll) from a disc image or main.dol: extract the
# executable, analyze, recompile, compile. Needs Python 3 and clang-cl (Visual Studio's or LLVM's);
# the runtime (ToadstoolReTour.exe) is not rebuilt. This is the step a first-run setup performs on
# the player's machine.
#   powershell -ExecutionPolicy Bypass -File tools/make_module.ps1 [-Disc <iso>] [-Dol <main.dol>] [-Out <dll>]
param(
  [string]$Disc = "Mario Golf: Toadstool Tour (USA).iso",
  [string]$Dol = "",
  [string]$Out = "build/windows-clang/mgtt_game.dll",
  [string]$Work = "build/module"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root  # -LiteralPath: install folders may contain [ ]
if (-not (Get-Command clang-cl -ErrorAction SilentlyContinue) -or -not (Get-Command ninja -ErrorAction SilentlyContinue)) {
  . "$PSScriptRoot\vsenv.ps1"
}

# Python 3: the py launcher or python on PATH (not the Microsoft Store stub).
$py = @()
$cmd = Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if ($cmd) { $py = @($cmd.Source, "-3") }
else {
  $cmd = Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($cmd) { $py = @($cmd.Source) }
}
if ($py.Count) { & $py[0] $py[1..9] -c "import sys; sys.exit(sys.version_info < (3, 8))" 2>$null; if ($LASTEXITCODE) { $py = @() } }
if (-not $py.Count) { Write-Error "Python 3.8 or newer is required (python.org)."; exit 1 }
function Invoke-Python { & $py[0] $py[1..9] -I @args }

# The recompiler rewrites every chunk; chunks left by another version must not be compiled in.
if (Test-Path -LiteralPath "$Work/gen") { Remove-Item -LiteralPath "$Work/gen" -Recurse -Force }
New-Item -ItemType Directory -Force "$Work/gen" | Out-Null
if (-not $Dol) {
  Invoke-Python tools/gcdisc.py $Disc $Work --dol-only; if ($LASTEXITCODE) { exit 1 }
  $Dol = "$Work/main.dol"
}
Invoke-Python tools/recomp/analyze.py $Dol "$Work/functions.json"; if ($LASTEXITCODE) { exit 1 }
# Code modules (overlays): the first start copies them from the disc next to the DOL (files/A/T/J ...).
$ovl = @()
$files = Join-Path (Split-Path -Parent $Dol) "files"
if (-not (Test-Path -LiteralPath $files)) { $files = "orig/files" }  # development tree
if (Test-Path -LiteralPath $files) { $ovl = @("config/overlays.txt", $files) }
Invoke-Python tools/recomp/recomp.py $Dol "$Work/functions.json" "config/sdk_symbols.txt,config/symbols.txt" config/hooks.txt "$Work/gen" @ovl
if ($LASTEXITCODE) { exit 1 }

# A small ninja file: parallel and incremental (unchanged chunks are not recompiled). Ninja sees only
# paths relative to the work folder: it opens files with the ANSI code page, so an install folder such as
# "Toadstool ReTour [Test] <non-ASCII>" cannot appear in it. The module-side runtime sources are copied
# next to the generated code, and the DLL is linked there and then copied to its destination.
$workAbs = if ([IO.Path]::IsPathRooted($Work)) { $Work } else { [IO.Path]::Combine($root, $Work) }
$workAbs = [IO.Path]::GetFullPath($workAbs)
$rtDir = [IO.Path]::Combine($workAbs, 'rt')
[IO.Directory]::CreateDirectory($rtDir) | Out-Null
foreach ($f in 'ctx.h', 'func_table.h', 'module_abi.h', 'module_rt.cpp') {
  [IO.File]::Copy([IO.Path]::Combine($root, 'src', 'runtime', $f), [IO.Path]::Combine($rtDir, $f), $true)
}
if (-not [IO.Path]::IsPathRooted($Out)) { $Out = [IO.Path]::Combine($root, $Out) }
$outAbs = [IO.Path]::GetFullPath($Out)
$lines = @(
  "cxxflags = /nologo /DWIN32 /D_WINDOWS /EHsc /O2 /Ob1 /DNDEBUG -std:c++20 -MD -Irt -Igen -Wno-unused-label -Wno-unused-variable -Wno-unreachable-code -Wno-parentheses-equality -Wno-tautological-compare",
  "rule cxx",
  "  command = clang-cl `$cxxflags /showIncludes -c `$in /Fo`$out",
  "  deps = msvc",
  "  description = CXX `$out",
  "rule dll",
  "  command = lld-link /nologo /DLL /OUT:`$out `$in",
  "  description = LINK `$out"
)
$objs = @()
$sources = @([IO.Directory]::GetFiles([IO.Path]::Combine($workAbs, 'gen'), '*.cpp') |
             ForEach-Object { 'gen/' + [IO.Path]::GetFileName($_) }) + 'rt/module_rt.cpp'
foreach ($src in $sources) {
  $obj = "obj/" + [IO.Path]::GetFileNameWithoutExtension($src) + ".obj"
  $lines += "build ${obj}: cxx $src"
  $objs += $obj
}
$lines += "build mgtt_game.dll: dll $($objs -join ' ')"
[IO.File]::WriteAllLines([IO.Path]::Combine($workAbs, 'build.ninja'), [string[]]$lines)
# Run in the work folder (set through the wide API), not ninja -C: a non-ASCII user name would not survive ANSI.
Set-Location -LiteralPath $workAbs
ninja
if ($LASTEXITCODE) { exit $LASTEXITCODE }
[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($outAbs)) | Out-Null
[IO.File]::Copy([IO.Path]::Combine($workAbs, 'mgtt_game.dll'), $outAbs, $true)
Write-Host "built $outAbs"
exit 0
