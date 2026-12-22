# rec_xr.ps1: records the headset's view (xr_capture.txt, docs/XR-CAPTURE.md) for one bout.
#
# The mod (with xr_capture.txt in the game folder) serves raw BGRA frames of one eye, put together
# as the runtime puts the headset's view together (the glows, jutsu, HUD, menus and lobby the game's
# window never shows), on \\.\pipe\tsushimavr_xr. This waits for that pipe, reads it with ffmpeg into
# bout<N>_xr.mp4 (h264_amf, 40 Mb/s), and, with -AudioTool, records the game's own sound beside it
# (process loopback, GhostOfTsushima.exe only: never the PC's mix) and muxes the two by their
# start clocks into bout<N>_xr_av.mp4. It ends when the game does (the pipe closes).
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\rec_xr.ps1 -Bout 412
#   ... -Bout 412 -Ffmpeg C:\path\ffmpeg.exe -OutDir C:\Apps\tsushimavr-recordings -Fps 60 -Width 1920 -Height 1080
#
# -Width/-Height/-Fps/-Pipe must match xr_capture.txt (`size W H`, `fps N`, `pipe <name>`); the
# mod's log says them: `xr capture: a reader is on \\.\pipe\tsushimavr_xr: 1920x1080 bgra frames`.
param(
    [Parameter(Mandatory = $true)][string]$Bout,
    [string]$OutDir = '',
    [string]$Ffmpeg = 'ffmpeg',
    [string]$Pipe = 'tsushimavr_xr',
    [int]$Width = 1920,
    [int]$Height = 1080,
    [int]$Fps = 60,
    [string]$Bitrate = '40M',
    [string]$AudioTool = '',
    [int]$WaitSeconds = 1800,
    [switch]$NoAudio
)
$ErrorActionPreference = 'Stop'

if (-not $OutDir) {
    $OutDir = if (Test-Path -LiteralPath 'C:\Apps\tsushimavr-recordings') { 'C:\Apps\tsushimavr-recordings' } else { (Get-Location).Path }
}
if (-not $AudioTool -and -not $NoAudio) {
    $default = 'C:\Apps\tsushimavr-recordings\tools\process_audio.exe'
    if (Test-Path -LiteralPath $default) { $AudioTool = $default }
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$video = Join-Path $OutDir "bout${Bout}_xr.mp4"
$startFile = Join-Path $OutDir "bout${Bout}_xr_start.txt"
$wav = Join-Path $OutDir "bout${Bout}_xr_game.wav"
$muxed = Join-Path $OutDir "bout${Bout}_xr_av.mp4"
$errors = Join-Path $OutDir "bout${Bout}_xr_ffmpeg_errors.txt"
$pipePath = "\\.\pipe\$Pipe"

function Get-UnixNow { [double]([DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()) / 1000.0 }
function Test-Pipe([string]$name) {
    try { return @([System.IO.Directory]::GetFiles('\\.\pipe\') | Where-Object { $_ -ieq "\\.\pipe\$name" }).Count -gt 0 } catch { return $false }
}

Write-Output "rec_xr: waiting for $pipePath (xr_capture.txt on, the game in the headset) ..."
$deadline = (Get-Date).AddSeconds($WaitSeconds)
while (-not (Test-Pipe $Pipe)) {
    if ((Get-Date) -gt $deadline) { throw "rec_xr: no $pipePath after $WaitSeconds s (is xr_capture.txt in the game folder?)" }
    Start-Sleep -Milliseconds 500
}

# The game's own sound (process loopback), started just before the video: its clock in the start file.
$audio = $null
$audioStart = $null
if ($AudioTool -and -not $NoAudio -and (Test-Path -LiteralPath $AudioTool)) {
    $audioStart = Get-UnixNow
    $audio = Start-Process -FilePath $AudioTool -ArgumentList @('--process', 'GhostOfTsushima.exe', '--out', "`"$wav`"") -PassThru -WindowStyle Hidden
}

# The video: raw BGRA frames, stamped by the wall clock as they arrive (a frame the mod drops does
# not shorten the video), made constant-rate again, BT.709 for the encoder.
$videoStart = Get-UnixNow
$lines = @("video $videoStart", "pipe $pipePath", "size ${Width}x${Height}", "fps $Fps")
if ($audioStart) { $lines += "audio $audioStart" }
Set-Content -LiteralPath $startFile -Value $lines -Encoding ascii
$ffArgs = @(
    '-hide_banner', '-loglevel', 'warning',
    '-use_wallclock_as_timestamps', '1',
    '-f', 'rawvideo', '-pix_fmt', 'bgra', '-video_size', "${Width}x${Height}", '-framerate', "$Fps",
    '-i', $pipePath,
    '-vf', 'scale=out_color_matrix=bt709:out_range=tv,format=nv12',
    '-fps_mode', 'cfr', '-r', "$Fps",
    '-c:v', 'h264_amf', '-b:v', $Bitrate,
    '-color_primaries', 'bt709', '-color_trc', 'bt709', '-colorspace', 'bt709', '-color_range', 'tv',
    '-movflags', '+frag_keyframe+empty_moov',
    '-y', "`"$video`""
)
Write-Output "rec_xr: $Ffmpeg $($ffArgs -join ' ')"
$ff = Start-Process -FilePath $Ffmpeg -ArgumentList $ffArgs -PassThru -NoNewWindow -RedirectStandardError $errors
$ff.WaitForExit()
Write-Output "rec_xr: the video ended (ffmpeg exit $($ff.ExitCode)): $video"

if ($audio) {
    # process_audio.exe stops when <wav>.stop appears (as rec_bout.sh stops it).
    New-Item -ItemType File -Force -Path "$wav.stop" | Out-Null
    if (-not $audio.WaitForExit(8000)) { Stop-Process -Id $audio.Id -Force -ErrorAction SilentlyContinue }
}
if ($audioStart -and (Test-Path -LiteralPath $wav) -and (Test-Path -LiteralPath $video)) {
    # The audio began $lead s before the video: that much of it is skipped (or the audio is
    # delayed if it began later). The start clocks are the script's; the mod's log line
    # `xr capture: a reader is on ...` is the video's first frame, within a frame of it.
    $lead = [math]::Round($videoStart - $audioStart, 3)
    $culture = [System.Globalization.CultureInfo]::InvariantCulture
    $audioIn = if ($lead -ge 0) { @('-ss', $lead.ToString($culture), '-i', "`"$wav`"") } else { @('-itsoffset', (-$lead).ToString($culture), '-i', "`"$wav`"") }
    $muxArgs = @('-hide_banner', '-loglevel', 'warning', '-i', "`"$video`"") + $audioIn +
        @('-map', '0:v:0', '-map', '1:a:0', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k', '-y', "`"$muxed`"")
    Write-Output "rec_xr: $Ffmpeg $($muxArgs -join ' ')"
    $mux = Start-Process -FilePath $Ffmpeg -ArgumentList $muxArgs -PassThru -NoNewWindow -Wait
    Write-Output "rec_xr: muxed (exit $($mux.ExitCode), audio lead $lead s): $muxed"
}
