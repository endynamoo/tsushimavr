# Checks every Log/LogLine format against its arguments with MSVC's /analyze (Log.h marks
# the format with _Printf_format_string_). A %s given a number crashed the game after every
# finisher in bouts 23 and 25. Run before a deploy that adds log lines; exits 1 on a mismatch, and
# when the build itself failed (2026-12-22: it used to say all was well then).
#   -Jobs <n>   how many files at once (default 6), at the lowest priority: it compiles the whole
#               DLL a second time, and a game or another build is often running
param([int]$Jobs = 6)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'build-analyze'
$log = Join-Path $dir 'analyze.log'
if (-not (Test-Path (Join-Path $dir 'CMakeCache.txt'))) {
    cmake -S $root -B $dir -G "Visual Studio 18 2026" -A x64 | Out-Null
}
# As errors, so a file with a mismatch is compiled, and told, again on every run until it is fixed:
# as warnings, a second run found its object made and said nothing.
$codes = @(6063..6069) + @(6270..6274) + @(6328, 6340)
$env:CL = '/analyze ' + (($codes | ForEach-Object { "/we$_" }) -join ' ')
$hadLast = $env:_CL_
$env:_CL_ = "-MP$Jobs"
$self = Get-Process -Id $PID
$priority = $self.PriorityClass
$self.PriorityClass = 'Idle'  # the build's programs take it over
$built = $false
try {
    # In a child scope without 'Stop': a line on stderr is no failure, the exit code says.
    & { $ErrorActionPreference = 'Continue'; cmake --build $dir --config Release --target tsushimavr -- '-m:2' *> $log }
    $built = $LASTEXITCODE -eq 0
} finally {
    $self.PriorityClass = $priority
    Remove-Item Env:CL
    $env:_CL_ = $hadLast
}
$bad = Select-String -Path $log -Pattern '(warning|error) C(606[3-9]|627[0-4]|6328|6340)' |
    ForEach-Object { $_.Line -replace ' \[.*$', '' } | Sort-Object -Unique
if ($bad) {
    $bad | ForEach-Object { Write-Output $_ }
    Write-Output "$(@($bad).Count) format mismatch(es)"
    exit 1
}
if (-not $built) {
    Select-String -Path $log -Pattern ' error [A-Z]+[0-9]+' | Select-Object -First 5 | ForEach-Object { Write-Output $_.Line }
    Write-Output "formats: NOT checked: the build failed (see $log)"
    exit 1
}
Write-Output 'formats: all log formats match their arguments'
