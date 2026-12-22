param([string]$OutputDirectory = "../dist/windows")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$output = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot $OutputDirectory))
$packageRoot = Join-Path $env:LOCALAPPDATA "Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe"
$toolchain = Get-ChildItem $packageRoot -Directory -Filter "llvm-mingw-*-ucrt-x86_64" | Select-Object -First 1
if(-not $toolchain) { throw "LLVM-MinGW UCRT is required" }
$bin = Join-Path $toolchain.FullName "bin"
New-Item -ItemType Directory -Force -Path $output | Out-Null
$sqlite = Join-Path $output "sqlite3.o"
if(!(Test-Path $sqlite) -or (Get-Item "$root/Sources/HistoryRepair/vendor/sqlite3.c").LastWriteTimeUtc -gt (Get-Item $sqlite).LastWriteTimeUtc) {
    & "$bin/x86_64-w64-mingw32-clang.exe" -O2 -c "$root/Sources/HistoryRepair/vendor/sqlite3.c" -o $sqlite
    if($LASTEXITCODE -ne 0) { throw "SQLite compilation failed" }
}
Push-Location $PSScriptRoot
try {
    & "$bin/llvm-windres.exe" --target=pe-x86-64 app.rc -O coff -o "$output/resources.o"
    if($LASTEXITCODE -ne 0) { throw "Resource compilation failed" }
    $compileArgs = @('-std=c++17','-O2','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00','-municode','-mwindows','-static','-static-libgcc','-static-libstdc++','-Wno-deprecated-literal-operator',
        '-I',"$root/Sources/ConfigRewrite/include",'-I',"$root/Sources/HistoryRepair/include",'-I',"$root/Sources/Diagnostics/include",'-I',"$root/Sources/OperationGuard/include",'-I',"$root/Sources/ConfigSources/include",'App.cpp','Platform.cpp',"$root/Sources/ConfigRewrite/config_rewrite.cpp", "$root/Sources/HistoryRepair/history_repair.cpp", $sqlite, "$root/Sources/Diagnostics/diagnostics.cpp","$root/Sources/OperationGuard/operation_guard.cpp","$root/Sources/ConfigSources/config_sources.cpp","$root/Sources/ConfigSources/runtime_probe.cpp","$output/resources.o",'-o',"$output/YilaiCodexSwitcher.exe",'-lcomctl32','-lshell32','-lole32','-luuid','-lgdi32','-luser32','-ladvapi32','-lwindowscodecs')
    $compileArgs += @('Updates.cpp', '-lwinhttp', '-lbcrypt', '-lversion', '-lmsimg32')
    & "$bin/x86_64-w64-mingw32-clang++.exe" @compileArgs
    if($LASTEXITCODE -ne 0) { throw "Windows compilation failed" }
    & "$bin/llvm-strip.exe" --strip-all "$output/YilaiCodexSwitcher.exe"
} finally { Pop-Location }
Get-Item "$output/YilaiCodexSwitcher.exe" | Select-Object FullName,Length

$manifest = [xml](Get-Content "$root/Windows/app.manifest" -Raw)
$version = ($manifest.assembly.assemblyIdentity.version -replace "\.0$", "")
Copy-Item -LiteralPath "$output/YilaiCodexSwitcher.exe" -Destination "$output/YilaiCodexSwitcher-v$version.exe" -Force
