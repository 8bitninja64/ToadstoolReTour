param([string]$Name, [int]$Wait = 140, [string]$Env = "MGTT_UNUSED=0", [string]$CacheFrom = "build\runs\pw2\appdata", [string]$Set = "", [string]$Shots = "")
# Frame-pacing benchmark: boots into a stroke-play round on hole 1 (A every 40 frames: shots, dialogs, the next
# hole; script frames = the game's pad reads, MGTT_INPUT_CLOCK=reads, so runs replay the same play) with MGTT_PERF and prints tools/dev/pacing_summary.py for it. Shader caches come from -CacheFrom
# (an APPDATA folder of an earlier run: warm caches), the save from your Card A.
#   powershell -ExecutionPolicy Bypass -File tools/dev/bench_match.ps1 -Name b1 [-Env "K=V;K2=V2"] [-Set "internal_res=4"]
$proj = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $proj
$card = "$env:APPDATA\Toadstool ReTour\USA\Card A"
$keys = "900:START,1000:START,1100:A,1180:A,1450:A,1650:A,1800:A,2000:A,2200:A," + ((0..300 | ForEach-Object { "$(2400 + 40*$_):A" }) -join ",")
$env:APPDATA = (Resolve-Path $CacheFrom).Path
$args2 = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "tools/dev/scripted_run.ps1", "-Name", $Name, "-Keys", $keys,
           "-Wait", $Wait, "-CardFrom", $card, "-Env", "MGTT_PERF=1;MGTT_TOPMOST=1;MGTT_INPUT_CLOCK=reads;$Env")
if ($Set) { $args2 += @("-Set", $Set) }
if ($Shots) { $args2 += @("-Shots", $Shots) }
powershell @args2 | Select-String "exit code|FATAL|panic"
python -I tools/dev/pacing_summary.py "build\runs\$Name\log.txt"
