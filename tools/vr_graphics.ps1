# Apply VR graphics settings while the game is closed.
#
#   powershell -ExecutionPolicy Bypass -File tools\vr_graphics.ps1 [-Width 2560 -Height 1440]
#
# -Stereo lowers four expensive effects. Matched-pair stereo needs twice the
# headset rate (144 fps for 72 Hz); below that, pairs repeat and moving hands can
# look doubled. All levels used here also appear in the game's own presets.
#
# The quality values are the game's own Very High preset, decoded from
# module+0x462260 (case 5) on build v1053.9.0623.1807. Lens effects that hurt in VR
# stay off. The whole settings key is exported to build\settings_backup first;
# double-click that .reg file to restore it.
param([int]$Width = 2560, [int]$Height = 1440, [switch]$Stereo)

$ErrorActionPreference = 'Stop'
if (Get-Process GhostOfTsushima -ErrorAction SilentlyContinue) {
    throw 'Close the game first: it can overwrite these settings when it exits.'
}

$name = "Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT"
$key = "HKCU:\$name\Graphics"
if (-not (Test-Path -LiteralPath $key)) { throw "Settings key not found: $key" }

$backupDir = Join-Path (Split-Path $PSScriptRoot) 'build\settings_backup'
New-Item -ItemType Directory -Force $backupDir | Out-Null
$backup = Join-Path $backupDir ("got_settings_{0:yyyyMMdd-HHmmss}.reg" -f (Get-Date))
& reg.exe export "HKCU\$name" $backup /y | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Settings backup failed; nothing was changed.' }

$settings = [ordered]@{
    # Window, never Borderless or Fullscreen (2026-12-12): the headset's size is resolution.txt's
    # (the mod gives it to the game), not the monitor's. VSync off: the headset sets the pace.
    Fullscreen = 0; ExclusiveFullscreen = 0; WindowMaximized = 0
    WindowWidth = $Width; WindowHeight = $Height; UserWindowWidth = $Width; UserWindowHeight = $Height; VSync = 0
    # Dynamic resolution: a target of 0 turns it off. Anything else lets the game
    # drop its resolution, which looks blurry in the headset.
    DynamicResolutionTargetFPS = 0
    # Very High preset.
    TextureQuality = 3; TextureFiltering = 3; ShadowQuality = 3
    AmbientOcclusionQuality = 2; LevelOfDetail = 3; TerrainDetail = 2
    HairQuality = 4; ScreenSpaceReflections = 3; ParticleLighting = 3
    VolumetricFogQuality = 3; ScreenSpaceShadows = 3
    Bloom = 1; WaterCaustics = 1
    # Name table at module+0x1485588: 0 Off, 1 SMAA, 2 SMAAT2x, 3 TAA, 4 DLAA,
    # 5 FSR native AA, 6 XeAA. No upscaling: the image is already magnified.
    AA = 5; UpscaleMethod = 0
    # Lens effects: off for comfort and sharpness.
    DOFQuality = 0; MotionBlurScale = 0; FilmGrainStrength = 0
    Vignette = 0; ScreenEffects = 0; LensFlares = 0
}
if ($Stereo) {
    $settings.ShadowQuality = 2
    $settings.VolumetricFogQuality = 1
    $settings.ScreenSpaceReflections = 1
    $settings.ParticleLighting = 1
}
foreach ($entry in $settings.GetEnumerator()) {
    $old = (Get-ItemProperty -LiteralPath $key).($entry.Key)
    if ($null -eq $old) { Write-Output "skipped $($entry.Key): not in this build"; continue }
    if ($old -ne $entry.Value) {
        Set-ItemProperty -LiteralPath $key -Name $entry.Key -Value $entry.Value -Type DWord
        Write-Output ("{0}: {1} -> {2}" -f $entry.Key, $old, $entry.Value)
    }
}
Write-Output "backup: $backup"
