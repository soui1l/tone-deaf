# When the capture stands still, a fresh recorder takes over by itself, once; and closing always works. Uses a test copy in a folder of its own with
# TD_FREEZE set: its capture thread stops after 5 seconds. Records display 2, about 45 seconds, so not while a game runs.
# Run after a test build: powershell -ExecutionPolicy Bypass -File tests\freeze.ps1
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
$t = "$PWD\build\freeze-test"; Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$t\clips" | Out-Null
Copy-Item build\dev\tone-deaf.exe $t
"[Recording]`r`nreplay=1`r`nsource=desktop`r`nmonitor=2`r`nwidth=1280`r`nheight=720`r`n[Audio]`r`nmic=0`r`nsystem=0`r`n[Clips]`r`noutput_dir=$t\clips`r`nscreenshot_dir=$t\clips`r`n[General]`r`nnotify=0`r`nstart_minimized=1`r`nstart_with_windows=0`r`n[Discord]`r`npost_my_clips=0`r`nrich_presence=0`r`n" | Set-Content "$t\tone-deaf.ini" -Encoding unicode
function Mine { @(Get-Process tone-deaf -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$t\tone-deaf.exe" }) }
function Until($seconds, $what) { for ($i = 0; $i -lt $seconds * 5; $i++) { if (& $what) { return $true }; Start-Sleep -Milliseconds 200 }; $false }
$bad = 0; function Check($ok, $what) { if ($ok) { "PASS $what" } else { "FAIL $what"; $script:bad++ } }
$env:TD_FREEZE = '1'
$one = Start-Process "$t\tone-deaf.exe" -ArgumentList '--minimized' -PassThru
$env:TD_FREEZE = $null
try {
    Check (Until 30 { $one.HasExited -and (Mine).Count -eq 1 }) 'a fresh recorder took over from the one that stood still'
    $two = Mine | Select-Object -First 1
    Check (Until 25 { (Get-Content "$t\tone-deaf.log" -Raw) -match 'keeps getting stuck' }) 'stuck again within 10 minutes: it says so'
    Start-Sleep 2
    Check ((Mine).Count -eq 1 -and (Mine)[0].Id -eq $two.Id) 'and does not start over and over'
    Add-Type 'using System; using System.Runtime.InteropServices; public static class W { public delegate bool P(IntPtr h, IntPtr l); [DllImport("user32")] public static extern bool EnumWindows(P p, IntPtr l); [DllImport("user32")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid); [DllImport("user32", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n); [DllImport("user32")] public static extern bool PostMessage(IntPtr h, int m, IntPtr w, IntPtr l);
        public static bool Close(int pid) { bool did = false; EnumWindows((h, l) => { int p; GetWindowThreadProcessId(h, out p); var s = new System.Text.StringBuilder(64); GetClassName(h, s, 64); if (p == pid && s.ToString() == "TAO") did = PostMessage(h, 0x10, IntPtr.Zero, IntPtr.Zero); return true; }, IntPtr.Zero); return did; } }'
    Check ([W]::Close($two.Id) -and (Until 25 { (Mine).Count -eq 0 })) 'closing it works although the capture stands still'
} finally { Mine | Stop-Process -Force }
"$(if ($bad) { "$bad FAILED" } else { 'ALL PASSED' })"; exit $bad
