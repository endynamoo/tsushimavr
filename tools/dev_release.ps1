# Local release pipeline: build a dev release of a commit (by default GitHub's main) from a
# clean copy, run every self-test, and package the zip that a new player gets. It can then
# install that zip into the game folder as a new player would, with the development files
# set aside, and put the development setup back afterwards.
#
#   powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1              # build origin/main
#   powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -IfNew       # only if main moved
#   powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -Install     # then install it
#   powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -RestoreDev  # undo -Install
#   powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -Ref <sha> -Tag v0.1.0-alpha-rc2  # a release
#
# Run it after every merge into main. Everything it makes is in build\release (ignored):
#   <sha>\src       the commit, from `git archive` (only what is committed)
#   <sha>\package   what goes into the game folder
#   TsushimaVR-dev-<date>-<sha>.zip, with manifest.txt inside (TsushimaVR-<tag>.zip with -Tag)
#   TsushimaVR-dev-<date>-<sha>.exe (TsushimaVR-<tag>.exe): the launcher on its own, for the release's
#                   second asset: a player can run it from anywhere, and it installs the zip
#                   (docs/INSTALL.md). Upload it renamed to TsushimaVR.exe.
#
# -Tag writes 'tag: <tag>' into the manifest, so that the launcher's update check knows the
# version without asking GitHub. Use the tag the release will have on GitHub.
#   devstate        the development files while a release is installed (-Install)
#
# -Install and -RestoreDev change the game folder: they refuse while the game runs.
# -GameDir is for tests with another folder; -GraphicsKey likewise uses another key under HKCU.
param(
    [string]$Ref = 'origin/main',
    [switch]$IfNew,
    [switch]$Force,
    [switch]$Install,
    [switch]$RestoreDev,
    [string]$GameDir = "C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT",
    [string]$GraphicsKey = "Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT\Graphics",
    [string]$OpenXrSource = '',
    [string]$Tag = ''
)

$ErrorActionPreference = 'Stop'
# MSBuild's helper processes outlive the build for minutes. Invoke-Logged no longer waits for them
# (2026-12-21), but fewer leftovers is still tidier.
$env:MSBUILDDISABLENODEREUSE = '1'
$repo = Split-Path -Parent $PSScriptRoot
$out = Join-Path $repo 'build\release'
$devstate = Join-Path $out 'devstate'
New-Item -ItemType Directory -Force $out | Out-Null

# The ASI loader: Ultimate ASI Loader v10.0.4 (MIT), the build that the development setup
# was tested with. It is installed as d3d12.dll, which the game loads from its folder.
$loaderUrl = 'https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.0.4/Ultimate-ASI-Loader-NoPDB_x64.zip'
$loaderZipSha = 'aed4a9ed3fe76cbd5ae7e62a25eccafdd05e0b5b585ff1995e51455ff387a4fb'
$loaderDllSha = 'aefcb1f8f74bf998c3f0ccf1576174da31bdb07ee37fb332aca184842bb97ffb'

# Each step reports how long the one before it took. On GitHub Actions the times are notes on
# the run too (anyone can read those, signed in or not).
$script:stepName = $null
$script:stepClock = [Diagnostics.Stopwatch]::StartNew()
function Note-Time([string]$what, [double]$seconds) {
    $line = '{0}: {1:N0} s' -f $what, $seconds
    Write-Host "   ($line)" -ForegroundColor DarkGray
    if ($env:GITHUB_ACTIONS -eq 'true') { Write-Host "::notice title=Time::$line" }
}
# CMake's own profile of a configure (--profiling-format=google-trace): the slowest commands, as
# notes. It showed GitHub's configure taking 19 s while the step took ~920 s (the wait, above).
function Note-SlowConfigure([string]$path, [int]$count = 12) {
    $events = Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
    $spans = New-Object System.Collections.Generic.List[object]
    $open = @{}
    foreach ($e in $events) {
        $what = ("$($e.name) $($e.args.functionArgs)" -replace '\s+', ' ').Trim()
        if ($what.Length -gt 90) { $what = $what.Substring(0, 90) + '...' }
        $where = "$($e.args.location)" -replace '^.*[\\/]src[\\/]', ''
        if ($e.ph -eq 'X') { $spans.Add([pscustomobject]@{ Ms = $e.dur / 1000.0; What = $what; Where = $where }) }
        elseif ($e.ph -eq 'B') {
            if (-not $open.ContainsKey($e.tid)) { $open[$e.tid] = New-Object System.Collections.Stack }
            $open[$e.tid].Push([pscustomobject]@{ Ts = $e.ts; What = $what; Where = $where })
        } elseif ($e.ph -eq 'E' -and $open.ContainsKey($e.tid) -and $open[$e.tid].Count -gt 0) {
            $b = $open[$e.tid].Pop()
            $spans.Add([pscustomobject]@{ Ms = ($e.ts - $b.Ts) / 1000.0; What = $b.What; Where = $b.Where })
        }
    }
    foreach ($s in ($spans | Sort-Object Ms -Descending | Select-Object -First $count)) {
        $line = '{0:N1} s  {1}  ({2})' -f ($s.Ms / 1000.0), $s.What, $s.Where
        Write-Host "   configure: $line" -ForegroundColor DarkGray
        if ($env:GITHUB_ACTIONS -eq 'true') { Write-Host "::notice title=Configure::$line" }
    }
}

function Step([string]$text) {
    if ($script:stepName) { Note-Time $script:stepName $script:stepClock.Elapsed.TotalSeconds }
    $script:stepName = $text
    $script:stepClock.Restart()
    if ($text) { Write-Host "== $text" -ForegroundColor Cyan }
}

function Quote([string]$arg) { if ($arg -match '[\s"]') { '"' + $arg.Replace('"', '\"') + '"' } else { $arg } }

# Runs a program with its output in a log. Returns its exit code.
# Waits for the program itself, not with Start-Process -Wait: in Windows PowerShell that waits for
# every process the program leaves behind too (the compiler checks' build helpers kept configure
# waiting ~15 minutes on GitHub after CMake had finished in 19 s) and polls about once a second
# (399 self-tests took 414 s instead of about 60). Reading Handle first keeps ExitCode readable.
function Invoke-Logged([string]$exe, [string[]]$arguments, [string]$log) {
    $line = ($arguments | ForEach-Object { Quote $_ }) -join ' '
    $options = @{ FilePath = $exe; NoNewWindow = $true; PassThru = $true
                  RedirectStandardOutput = $log; RedirectStandardError = "$log.err" }
    if ($line) { $options.ArgumentList = $line }
    $p = Start-Process @options
    $null = $p.Handle
    $p.WaitForExit()
    return $p.ExitCode
}

# Only a game that runs from this folder: another copy does not matter.
function Test-GameRunning {
    $exe = Join-Path $GameDir 'GhostOfTsushima.exe'
    foreach ($p in Get-Process GhostOfTsushima -ErrorAction SilentlyContinue) {
        if (-not $p.Path -or $p.Path -eq $exe) { return $true }
    }
    return $false
}

function Sha256([string]$path) { return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLower() }

# The names and patterns of the mod's files, from the uninstall script itself, so that the
# two lists cannot differ.
function Get-ModFiles([string]$uninstallScript) {
    $text = Get-Content -LiteralPath $uninstallScript -Raw
    $names = [regex]::Match($text, '(?s)\$names = @\((.*?)\r?\n\)').Groups[1].Value
    $patterns = [regex]::Match($text, '\$patterns = @\((.*?)\)').Groups[1].Value
    return @{
        Names = [regex]::Matches(($names -replace '(?m)#.*$', ''), "'([^']+)'") | ForEach-Object { $_.Groups[1].Value }
        Patterns = [regex]::Matches($patterns, "'([^']+)'") | ForEach-Object { $_.Groups[1].Value }
    }
}

# --- Put the development setup back -------------------------------------------------------

if ($RestoreDev) {
    if (-not (Test-Path -LiteralPath (Join-Path $devstate 'from.txt'))) { throw 'No release is installed by this script (build\release\devstate is empty).' }
    if (Test-GameRunning) { throw 'Close the game first.' }
    $from = (Get-Content -LiteralPath (Join-Path $devstate 'from.txt') -Raw).Trim()
    if ($from -ne $GameDir) { throw "The development files are from $from, not $GameDir." }
    Step 'Removing the release with its own uninstall script'
    $script = Join-Path $GameDir 'TsushimaVR-uninstall.ps1'
    if (Test-Path -LiteralPath $script) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $script -Yes -NoPause -GraphicsKey $GraphicsKey
        if ($LASTEXITCODE -ne 0) { throw 'The uninstall script failed: see above. The development files are still in build\release\devstate.' }
        Start-Sleep -Seconds 5  # it removes itself a moment later
    } else {
        Write-Host 'The release was already uninstalled (as a player might).'
    }
    Step 'Putting the development files back'
    $files = Join-Path $devstate 'files'
    foreach ($file in Get-ChildItem -LiteralPath $files -Recurse -File) {
        $relative = $file.FullName.Substring($files.Length + 1)
        $target = Join-Path $GameDir $relative
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Move-Item -LiteralPath $file.FullName -Destination $target -Force
    }
    $reg = Join-Path $devstate 'graphics.reg'
    if (Test-Path -LiteralPath $reg) {
        $code = Invoke-Logged 'reg.exe' @('import', $reg) (Join-Path $out 'reg_import.log')
        if ($code -ne 0) { throw "The graphics settings could not be put back: import $reg by hand." }
    }
    Remove-Item -Recurse -Force $devstate
    Write-Host 'The development setup is back.' -ForegroundColor Green
    exit 0
}

# --- Build and package --------------------------------------------------------------------

Step "Finding $Ref"
if ($Ref -like 'origin/*') {
    $code = Invoke-Logged 'git' @('-C', $repo, 'fetch', 'origin') (Join-Path $out 'fetch.log')
    if ($code -ne 0) { throw 'git fetch failed: see build\release\fetch.log' }
}
$sha = (& git -C $repo rev-parse --verify "$Ref^{commit}").Trim()
if ($LASTEXITCODE -ne 0 -or $sha.Length -ne 40) { throw "No such commit: $Ref" }
$short = $sha.Substring(0, 7)
$subject = (& git -C $repo log -1 --format=%s $sha).Trim()
Write-Host "$short  $subject"

$work = Join-Path $out $short
# -Tag auto: the rolling alpha's next number, 0.1.x with x = the last v0.1.* tag's x plus the
# commits since it (the owner, 2026-12-05). The same number the launcher shows for a dev build.
if ($Tag -eq 'auto') {
    $describe = (& git -C $repo describe --tags --long --match 'v0.1.*' $sha 2>$null)
    if ($describe -match '^v0\.1\.(\d+)-(\d+)-g') { $Tag = 'v0.1.' + ([int]$Matches[1] + [int]$Matches[2]) }
    else { throw "-Tag auto: no v0.1.* tag behind $short" }
    Write-Host "tag: $Tag"
}
if ($Tag -and $Tag -notmatch '^v\d+\.\d+\.\d+(-[A-Za-z0-9.-]+)?$') { throw "Not a version tag: $Tag (like v0.1.0-alpha-rc2)" }
$zipName = if ($Tag) { "TsushimaVR-$Tag.zip" } else { "TsushimaVR-dev-$(Get-Date -Format yyyyMMdd)-$short.zip" }
# A tagged release is always built afresh: an earlier zip of the commit has no tag in it.
$existing = if ($Tag) { $null } else { Get-ChildItem -LiteralPath $out -Filter "TsushimaVR-dev-*-$short.zip" -ErrorAction SilentlyContinue | Select-Object -First 1 }
$last = Join-Path $out 'last.txt'
if ($IfNew -and (Test-Path -LiteralPath $last) -and (Get-Content -LiteralPath $last -Raw).Trim() -eq $sha -and $existing) {
    Write-Host "Already released: $($existing.Name)"
    if (-not $Install) { exit 0 }
}

if ($existing -and -not $Force) {
    $zip = $existing.FullName
    Write-Host "Using the release that was already built: $($existing.Name)"
} else {
    if (Test-Path -LiteralPath $work) { Remove-Item -Recurse -Force $work }
    $src = Join-Path $work 'src'
    New-Item -ItemType Directory -Force $src | Out-Null

    Step 'A clean copy of the commit'
    $archive = Join-Path $work 'source.zip'
    $code = Invoke-Logged 'git' @('-C', $repo, 'archive', '--format=zip', '-o', $archive, $sha) (Join-Path $work 'archive.log')
    if ($code -ne 0) { throw 'git archive failed' }
    Expand-Archive -LiteralPath $archive -DestinationPath $src
    Remove-Item -LiteralPath $archive

    Step 'Configuring and building from scratch (Release)'
    $build = Join-Path $src 'build'
    $configure = @('-S', $src, '-B', $build)
    # The source is a git archive (no git): the version and commit for the launcher come from here.
    if ($Tag -match '^v(\d+\.\d+\.\d+)') { $configure += "-DTSUSHIMAVR_VERSION=$($Matches[1])" }
    $configure += "-DTSUSHIMAVR_COMMIT=$short"
    if ($OpenXrSource) { $configure += "-DFETCHCONTENT_SOURCE_DIR_OPENXR=$OpenXrSource" }
    $profile = Join-Path $work 'configure-profile.json'
    # Opt-in (TSV_PROFILE_CONFIGURE=1): it found the 15-minute wait (Invoke-Logged), and GitHub shows
    # only 10 notes a step, so on every run it would push the step times out.
    if ($env:TSV_PROFILE_CONFIGURE) {
        $configure += "--profiling-output=$profile"
        $configure += '--profiling-format=google-trace'
    }
    $code = Invoke-Logged 'cmake' $configure (Join-Path $work 'configure.log')
    if ($code -ne 0) { throw "CMake failed: see $work\configure.log" }
    if (Test-Path -LiteralPath $profile) {
        try { Note-SlowConfigure $profile } catch { Write-Host "   (the configure profile could not be read: $_)" }
    }
    Note-Time 'Configure' $script:stepClock.Elapsed.TotalSeconds
    $code = Invoke-Logged 'cmake' @('--build', $build, '--config', 'Release', '--parallel') (Join-Path $work 'build.log')
    if ($code -ne 0) { throw "The build failed: see $work\build.log" }
    $bin = Join-Path $build 'bin'

    Step 'Self-tests'
    $results = @()
    $failed = 0
    foreach ($test in Get-ChildItem -LiteralPath $bin -Filter '*_selftest.exe') {
        $log = Join-Path $work ($test.BaseName + '.log')
        $testClock = [Diagnostics.Stopwatch]::StartNew()
        $code = Invoke-Logged $test.FullName @() $log
        if ($testClock.Elapsed.TotalSeconds -ge 15) { Note-Time $test.BaseName $testClock.Elapsed.TotalSeconds }
        $summary = (Get-Content -LiteralPath $log | Select-Object -Last 1)
        if ($code -ne 0) { $failed++; Write-Host "FAIL $($test.BaseName): $summary" -ForegroundColor Red }
        $results += "$($test.BaseName): $(if ($code -eq 0) { 'pass' } else { 'FAIL' })  $summary"
    }
    Write-Host "$($results.Count - $failed)/$($results.Count) pass"
    if ($failed -gt 0 -or $results.Count -eq 0) { throw 'Self-tests failed: no release was made.' }

    Step 'The ASI loader'
    $loaderDir = Join-Path $out 'loader'
    $loader = Join-Path $loaderDir 'dinput8.dll'
    if (-not (Test-Path -LiteralPath $loader) -or (Sha256 $loader) -ne $loaderDllSha) {
        if (Test-Path -LiteralPath $loaderDir) { Remove-Item -Recurse -Force $loaderDir }
        New-Item -ItemType Directory -Force $loaderDir | Out-Null
        $loaderZip = Join-Path $loaderDir 'loader.zip'
        Invoke-WebRequest -UseBasicParsing -Uri $loaderUrl -OutFile $loaderZip
        if ((Sha256 $loaderZip) -ne $loaderZipSha) { throw 'The ASI loader download is not the pinned one.' }
        Expand-Archive -LiteralPath $loaderZip -DestinationPath $loaderDir
        if ((Sha256 $loader) -ne $loaderDllSha) { throw 'The ASI loader is not the pinned one.' }
    }

    Step 'Packaging'
    $package = Join-Path $work 'package'
    New-Item -ItemType Directory -Force $package | Out-Null
    foreach ($name in 'tsushimavr.asi', 'tsushimavr.ini', 'TsushimaVR.exe', 'TsushimaVR-uninstall.ps1', 'TsushimaVR-uninstall.bat', 'TsushimaVR-safe-mode.bat') {
        Copy-Item -LiteralPath (Join-Path $bin $name) -Destination $package
    }
    Copy-Item -LiteralPath $loader -Destination (Join-Path $package 'd3d12.dll')
    # No settings files in the zip (the owner, 2026-12-03: a tidy zip): the launcher writes the
    # tested settings on its first start in a game folder that has none of them, and never
    # touches a folder that has any. They are checked here all the same.
    $check = Join-Path $work 'tested-check'
    if (Test-Path -LiteralPath $check) { Remove-Item -Recurse -Force $check }
    New-Item -ItemType Directory -Force $check | Out-Null
    $tested = Start-Process -FilePath (Join-Path $bin 'TsushimaVR.exe') -ArgumentList "--write-tested-settings `"$check`"" -PassThru
    $null = $tested.Handle
    $tested.WaitForExit()
    if ($tested.ExitCode -ne 0) { throw 'The tested settings could not be written.' }
    $docs = Join-Path $package 'TsushimaVR'
    New-Item -ItemType Directory -Force $docs | Out-Null
    Copy-Item -LiteralPath (Join-Path $src 'LICENSE'), (Join-Path $src 'THIRD_PARTY_NOTICES.md') -Destination $docs
    Copy-Item -LiteralPath (Join-Path $src 'docs\INSTALL.md') -Destination (Join-Path $package 'TsushimaVR-INSTALL.md')
    # The Controls page's clips (docs/CONTROL-CLIPS.md), when there are any: game footage that
    # the owner approved and that is never committed, so from this checkout's
    # build\clips_controls. The launcher finds them in TsushimaVR\clips beside itself.
    $clipSource = Join-Path $repo 'build\clips_controls'
    $clipFiles = @(Get-ChildItem -LiteralPath $clipSource -Filter '*.gif' -File -ErrorAction SilentlyContinue)
    if ($clipFiles.Count -gt 0) {
        $clipDir = Join-Path $docs 'clips'
        New-Item -ItemType Directory -Force $clipDir | Out-Null
        $clipFiles | Copy-Item -Destination $clipDir
        Write-Host "Clips: $($clipFiles.Count) from $clipSource"
    }

    $manifest = @("TsushimaVR dev release", "commit: $sha") + $(if ($Tag) { @("tag: $Tag") } else { @() }) + @("subject: $subject",
                  "built: $(Get-Date -Format 'yyyy-MM-dd HH:mm')", '', 'self-tests:') + $results + @('', 'files (sha256):')
    foreach ($file in Get-ChildItem -LiteralPath $package -Recurse -File) {
        $manifest += "$(Sha256 $file.FullName)  $($file.FullName.Substring($package.Length + 1))"
    }
    $manifest | Set-Content -LiteralPath (Join-Path $docs 'manifest.txt') -Encoding UTF8

    $zip = Join-Path $out $zipName
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
    Compress-Archive -Path (Join-Path $package '*') -DestinationPath $zip
    # The launcher on its own, the release's second asset (the same file as in the zip).
    Copy-Item -LiteralPath (Join-Path $package 'TsushimaVR.exe') -Destination ([IO.Path]::ChangeExtension($zip, '.exe')) -Force
    Set-Content -LiteralPath $last -Value $sha
    Write-Host "Release: $zip" -ForegroundColor Green
    Step $null
}

if (-not $Install) { exit 0 }

# --- Install it as a new player would -----------------------------------------------------

Step "Installing as a new player, in $GameDir"
if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'GhostOfTsushima.exe'))) { throw "The game is not in $GameDir" }
if (Test-GameRunning) { throw 'Close the game first.' }
if (Test-Path -LiteralPath (Join-Path $devstate 'from.txt')) { throw 'A release is installed already: run -RestoreDev first.' }

# 1. Set the development files aside: everything the uninstall script would remove, and the
#    loader. The graphics settings are kept as a .reg file.
$files = Join-Path $devstate 'files'
New-Item -ItemType Directory -Force $files | Out-Null
Set-Content -LiteralPath (Join-Path $devstate 'from.txt') -Value $GameDir
$code = Invoke-Logged 'reg.exe' @('export', "HKCU\$GraphicsKey", (Join-Path $devstate 'graphics.reg'), '/y') (Join-Path $out 'reg_export.log')
if ($code -ne 0) { Write-Host 'No graphics settings to keep (the game was never started).' }
$extract = Join-Path $out 'zip-check'
if (Test-Path -LiteralPath $extract) { Remove-Item -Recurse -Force $extract }
Expand-Archive -LiteralPath $zip -DestinationPath $extract
$mod = Get-ModFiles (Join-Path $extract 'TsushimaVR-uninstall.ps1')
$aside = @()
foreach ($name in $mod.Names + @('d3d12.dll', 'dinput8.dll', 'assets\proxy_body.bin', 'assets\proxy_body.json', 'assets\gadget_models.bin', 'TsushimaVR-uninstall.ps1', 'TsushimaVR-uninstall.bat', 'TsushimaVR-INSTALL.md')) {
    foreach ($candidate in (Join-Path $GameDir $name), (Join-Path $GameDir "$name.off")) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { $aside += Get-Item -LiteralPath $candidate }
    }
}
foreach ($pattern in $mod.Patterns) { $aside += Get-ChildItem -LiteralPath $GameDir -Filter $pattern -File }
$docsDir = Join-Path $GameDir 'TsushimaVR'
if (Test-Path -LiteralPath $docsDir) { $aside += Get-ChildItem -LiteralPath $docsDir -Recurse -File }
foreach ($file in $aside | Sort-Object FullName -Unique) {
    $relative = $file.FullName.Substring($GameDir.TrimEnd('\').Length + 1)
    $target = Join-Path $files $relative
    New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
    Move-Item -LiteralPath $file.FullName -Destination $target
}
Write-Host "Development files set aside: $(@($aside | Sort-Object FullName -Unique).Count) (in build\release\devstate)"

# 2. The zip, as a player unzips it into the game folder.
Expand-Archive -LiteralPath $zip -DestinationPath $GameDir -Force
Remove-Item -Recurse -Force $extract
Write-Host "Installed $(Split-Path -Leaf $zip)." -ForegroundColor Green
Write-Host "Now be a new player: open TsushimaVR.exe in the game folder, or start the game from Steam."
Write-Host "Afterwards: tools\dev_release.ps1 -RestoreDev puts the development setup back."
