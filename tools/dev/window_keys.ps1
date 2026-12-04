param([string]$Name, [string]$Plan, [int]$Wait = 40, [string]$Env = "", [string]$Textures = "")
# Windowed run driven by real keyboard input (for host-side features: the F1 menu, fast-forward), with
# window captures. Isolated like scripted_run.ps1 (build/runs/<Name>, own APPDATA with a copy of your save,
# settings and caches); the window is 960x540 and topmost so the keys and captures reach it.
#   -Plan "8:down:TAB,12:shot:ff,12.5:up:TAB,15:tap:F1,17:shot:menu"   (seconds:action:arg)
#   actions: down/up/tap <key name: TAB F1 ESCAPE RETURN SPACE UP DOWN LEFT RIGHT BACK F9 F12>, shot <file name>
#   -Env "K=V|K2=V2" (| separated, so MGTT_SET values can hold ;)
$proj = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$root = Join-Path $proj "build\runs\$Name"
if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
New-Item -ItemType Directory -Force "$root\build\shots", "$root\appdata\Toadstool ReTour\USA" | Out-Null
$card = "$env:APPDATA\Toadstool ReTour\USA\Card A"
if (Test-Path -LiteralPath $card) { Copy-Item -Recurse -LiteralPath $card "$root\appdata\Toadstool ReTour\USA\Card A" }
foreach ($f in 'settings.ini', 'dawn_cache.db', 'dawn_cache.db-wal', 'dawn_cache.db-shm', 'pipeline_cache.db', 'pipeline_cache.db-wal', 'pipeline_cache.db-shm', 'shader_cache.stamp') {
  $src = "$env:APPDATA\Toadstool ReTour\$f"
  if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src "$root\appdata\Toadstool ReTour\$f" }
}
# -Textures <folder>: a texture pack (Dolphin layout, e.g. %APPDATA%\Toadstool ReTour\Textures\GFTE01) for this run, copied as Textures\<its folder name>
if ($Textures) { Copy-Item -Recurse -LiteralPath $Textures "$root\appdata\Toadstool ReTour\Textures\$(Split-Path -Leaf $Textures)" }
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class WK {
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
}
"@
[void][WK]::SetProcessDPIAware()  # window rects in physical pixels, as CopyFromScreen uses
function Send-Key([string]$key, [bool]$down) {
  $v = [byte]$vk[$key]; $scan = [byte][WK]::MapVirtualKey($v, 0)
  $flags = [uint32]$(if ($down) { 0 } else { 2 }); if ($v -ge 0x25 -and $v -le 0x28) { $flags = $flags -bor 1 }  # arrows: extended
  [WK]::keybd_event($v, $scan, $flags, [UIntPtr]::Zero)
}
$vk = @{ TAB = 0x09; F1 = 0x70; ESCAPE = 0x1B; RETURN = 0x0D; SPACE = 0x20; UP = 0x26; DOWN = 0x28; LEFT = 0x25; RIGHT = 0x27; BACK = 0x08; F9 = 0x78; F12 = 0x7B }
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = "$proj\build\windows-clang\ToadstoolReTour.exe"
$psi.Arguments = "--disc `"$proj\Mario Golf - Toadstool Tour (USA).rvz`""
$psi.WorkingDirectory = $root
$psi.UseShellExecute = $false; $psi.RedirectStandardError = $true; $psi.RedirectStandardOutput = $true
$psi.EnvironmentVariables["APPDATA"] = "$root\appdata"
$psi.EnvironmentVariables["MGTT_TOPMOST"] = "1"
$psi.EnvironmentVariables["MGTT_SET"] = "window_width=960;window_height=540;update_check=off;fullscreen=off"
foreach ($kv in ($Env -split "\|" | Where-Object { $_ })) { $k, $v = $kv -split "=", 2; $psi.EnvironmentVariables[$k] = $v }
$p = [System.Diagnostics.Process]::Start($psi)
$e = $p.StandardError.ReadToEndAsync(); $o = $p.StandardOutput.ReadToEndAsync()
$t0 = Get-Date
foreach ($step in ($Plan -split ",")) {
  $at, $act, $arg = $step -split ":", 3
  while (((Get-Date) - $t0).TotalSeconds -lt [double]$at) { Start-Sleep -Milliseconds 50 }
  $p.Refresh(); $h = $p.MainWindowHandle
  if ($h -ne [IntPtr]::Zero) { [void][WK]::SetForegroundWindow($h) }
  switch ($act) {
    "down" { Send-Key $arg $true }
    "up" { Send-Key $arg $false }
    "tap" { Send-Key $arg $true; Start-Sleep -Milliseconds 120; Send-Key $arg $false }
    "shot" {
      $r = New-Object WK+RECT; [void][WK]::GetClientRect($h, [ref]$r)
      $pt = New-Object WK+POINT; [void][WK]::ClientToScreen($h, [ref]$pt)
      $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
      $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
      $bmp.Save("$root\$arg.png"); $g.Dispose(); $bmp.Dispose()
    }
  }
  "[$Name] $([math]::Round(((Get-Date) - $t0).TotalSeconds, 1)) s: $act $arg"
}
$left = $Wait - ((Get-Date) - $t0).TotalSeconds
if ($left -gt 0 -and -not $p.WaitForExit([int]($left * 1000))) { }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
$log = $e.Result + $o.Result
[IO.File]::WriteAllText("$root\log.txt", $log)
$log -split "`n" | Select-String -Pattern "FATAL|panic|error\]|skip intro|presented|fast boot" | ForEach-Object { "[$Name] " + $_.Line.Trim() } | Select-Object -Last 15
