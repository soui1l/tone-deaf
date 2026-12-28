# Builds dist\tone-deaf.exe (single static exe, no DLLs to ship; the game capture hook DLL is embedded in it) and
# dist\paint.exe (the clip bot: a program of its own, made of the same source files), each with its installer.
# Run: powershell -ExecutionPolicy Bypass -File build.ps1
# e.g. -Out build\dev\tone-deaf.exe to build next to a running copy (paint.exe goes there too); -Only paint or -Only tone-deaf for just
# that one; -AtOnce 4 when memory is short
param([string]$Out = 'dist\tone-deaf.exe', [int]$AtOnce = 8, [ValidateSet('', 'paint', 'tone-deaf', 'dashboard')][string]$Only = '')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
. .\tools\env.ps1
New-Item -ItemType Directory -Force dist, build, (Split-Path $Out) | Out-Null
# The self-test (src\selftest.cpp) is only built into test copies, never into dist, which is what people install.
$SelfTest = (Split-Path $Out) -ne 'dist'
# Code signing: tools\sign.local.ps1 (git-ignored: it names your signing account) gets the path of a file to sign.
# Every file is signed before it is embedded in the next one. Without that script the build works but is unsigned.
function Sign($File) {
    if (-not (Test-Path tools\sign.local.ps1)) { return Write-Warning "$File is NOT signed: Windows will say 'unknown publisher' (docs\SIGNING.md)" }
    & .\tools\sign.local.ps1 (Resolve-Path $File).Path | Out-Host
    $s = Get-AuthenticodeSignature $File
    if ($s.Status -ne 'Valid' -or -not $s.TimeStamperCertificate) { throw "signing $File failed: $($s.Status), $($s.StatusMessage)" }
}
if ($Only -in '', 'tone-deaf') {
clang++ -O2 -std=c++20 -shared -static -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE `
    src\hook\tone-deaf-hook.cpp -o build\tone-deaf-hook.dll -ld3d11 -ldxgi '-Wl,--exclude-all-symbols'
if ($LASTEXITCODE) { throw 'hook compile failed' }
x86_64-w64-mingw32-strip build\tone-deaf-hook.dll
Sign build\tone-deaf-hook.dll
}
$Flags = '-O2','-std=c++20','-static','-mwindows','-municode','-D_WIN32_WINNT=0x0A00','-DWINVER=0x0A00','-DUNICODE','-D_UNICODE'
$Src = 'src\app.cpp','src\log.cpp','src\settings.cpp','src\hotkeys.cpp','src\recorder.cpp','src\library.cpp','src\games.cpp','src\overlay.cpp','src\inputviz.cpp','src\discord.cpp','src\bot.cpp','src\botconf.cpp','src\webview.cpp','src\image.cpp','src\link.cpp','src\sound.cpp','src\menu.cpp','src\wgc.cpp','src\editor.cpp','src\video.cpp','src\audio.cpp','src\replay.cpp','src\game.cpp','src\update.cpp','src\ui\ui.cpp','src\ui\window.cpp','src\ui\page_home.cpp','src\ui\page_clips.cpp','src\ui\page_editor.cpp','src\ui\page_games.cpp','src\ui\page_settings.cpp','src\ui\colorpick.cpp','src\ui\page_perf.cpp'
$PaintSrc = 'src\paint.cpp','src\dash.cpp','src\ui\ui.cpp','src\log.cpp','src\bot.cpp','src\botconf.cpp','src\webview.cpp','src\discord.cpp','src\library.cpp','src\editor.cpp','src\image.cpp','src\video.cpp','src\replay.cpp','src\inputviz.cpp','src\game.cpp','src\wgc.cpp'
$DashSrc = 'src\dashmain.cpp','src\dash.cpp','src\ui\ui.cpp','src\log.cpp','src\botconf.cpp','src\discord.cpp','src\image.cpp'
$Libs = '-ld3d11','-ldxgi','-ld2d1','-ldwrite','-lwindowscodecs','-ldwmapi','-lshcore','-lpdh','-lbcrypt','-lversion','-lmfplat','-lmf','-lmfreadwrite','-lmfuuid','-lole32','-loleaut32','-luuid','-lshell32','-lshlwapi','-luser32','-lgdi32','-lpsapi','-lstrmiids','-ldxguid','-lruntimeobject','-lmmdevapi','-lwinmm','-ld3dcompiler','-lwinhttp','-lcrypt32','-lcabinet'
function Build($Exe, $Files, $Res, $Def, $Link) {   # one program and, next to it, its installer. $Def: -DPAINT for paint
    $rc = 'build\' + [IO.Path]::GetFileNameWithoutExtension($Res) + '.res.o'
    x86_64-w64-mingw32-windres $Res -O coff @Def -o $rc
    if ($LASTEXITCODE) { throw 'windres failed' }
    if ($SelfTest) {   # a test copy: only the files that changed, a few at a time (build\obj). dist is always compiled whole.
        New-Item -ItemType Directory -Force build\obj | Out-Null
        $Head = (Get-ChildItem src -Recurse -Filter *.h | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime
        $Jobs = @()
        $Files = foreach ($f in $Files) {
            $o = 'build\obj\' + [IO.Path]::GetFileNameWithoutExtension($f) + '.o'; $o
            $built = (Get-Item $o -ErrorAction SilentlyContinue).LastWriteTime
            if ($built -gt $Head -and $built -gt (Get-Item $f).LastWriteTime) { continue }
            Remove-Item $o -ErrorAction SilentlyContinue
            while (@($Jobs | Where-Object { -not $_.HasExited }).Count -ge $AtOnce) { Start-Sleep -Milliseconds 100 }
            $p = Start-Process clang++ -ArgumentList ($Flags + '-DTD_SELFTEST', '-Wno-unused-command-line-argument', '-c', $f, '-o', $o) -NoNewWindow -PassThru; $null = $p.Handle; $p.PriorityClass = 'BelowNormal'; $Jobs += $p
        }
        $Jobs | ForEach-Object { $_.WaitForExit(); if ($_.ExitCode) { throw 'compile failed' } }
    }
    clang++ @Flags @Link @Files $rc -o $Exe @Libs
    if ($LASTEXITCODE) { throw 'compile failed' }
    x86_64-w64-mingw32-strip $Exe
    Sign $Exe
    "built $Exe ({0:N0} KB)" -f ((Get-Item $Exe).Length / 1KB)
    # the installer embeds the exe just built
    Copy-Item $Exe build\payload.exe -Force
    x86_64-w64-mingw32-windres src\setup.rc -O coff @Def -o build\setup.res.o
    if ($LASTEXITCODE) { throw 'setup windres failed' }
    $Setup = $Exe -replace '\.exe$', '-setup.exe'
    clang++ -O2 -std=c++20 -static -mwindows -municode -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE @Def src\setup.cpp build\setup.res.o -o $Setup -lole32 -lshell32 -luuid -ladvapi32
    if ($LASTEXITCODE) { throw 'setup compile failed' }
    x86_64-w64-mingw32-strip $Setup
    Sign $Setup
    "built $Setup ({0:N0} KB)" -f ((Get-Item $Setup).Length / 1KB)
}
# paint shares files with the recorder but not its work: gc-sections leaves out what it never calls (capture, the game hook).
# paint-setup.exe is the owner's own: it never goes into a GitHub release.
if ($Only -in '', 'paint') { Build (Join-Path (Split-Path $Out) 'paint.exe') $PaintSrc 'src\paint.rc' @('-DPAINT') @('-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections') }
# paint's dashboard. Its installer carries the bot for a Linux server: build\server.zip, made by src\server\build.sh on Debian.
if ($Only -in '', 'dashboard') {
    $Def = @('-DPAINT', '-DDASH')
    if (Test-Path build\server.zip) { $Def += '-DSERVER' } else { Write-Warning 'no build\server.zip: this dashboard can connect to a server, but not make the files for one' }
    Build (Join-Path (Split-Path $Out) 'paint-dashboard.exe') $DashSrc 'src\dash.rc' $Def @('-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections')
}
if ($Only -in 'paint', 'dashboard') { return }
Build $Out ($Src + $(if ($SelfTest) { 'src\selftest.cpp' })) 'src\tone-deaf.rc' @() @()
# synthetic benchmark game (bench/medal): TaoBenchGame.exe <frames.bin> [shader iterations] [display number]
clang++ -O2 -std=c++20 -static -mwindows -municode -D_WIN32_WINNT=0x0A00 bench\medal\loadgame.cpp -o build\TaoBenchGame.exe -ld3d11 -ldxgi -ld3dcompiler -luser32
if ($LASTEXITCODE) { throw 'bench game compile failed' }
