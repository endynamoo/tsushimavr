# Checks every Log/LogLine format against its arguments with MSVC's /analyze (Log.h marks
# the format with _Printf_format_string_). A %s given a number crashed the game after every
# finisher in bouts 23 and 25. Run before a deploy that adds log lines; exits 1 on a mismatch.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'build-analyze'
$log = Join-Path $dir 'analyze.log'
if (-not (Test-Path (Join-Path $dir 'CMakeCache.txt'))) {
    cmake -S $root -B $dir -G "Visual Studio 18 2026" -A x64 | Out-Null
}
$env:CL = '/analyze'
try {
    cmake --build $dir --config Release --target tsushimavr -- -m *> $log
} finally {
    Remove-Item Env:CL
}
$bad = Select-String -Path $log -Pattern 'warning C(606[3-9]|627[0-4]|6328|6340)' |
    ForEach-Object { $_.Line -replace ' \[.*$', '' } | Sort-Object -Unique
if ($bad) {
    $bad | ForEach-Object { Write-Output $_ }
    Write-Output "$(@($bad).Count) format mismatch(es)"
    exit 1
}
Write-Output 'formats: all log formats match their arguments'
