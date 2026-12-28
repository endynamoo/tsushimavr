# Which programs the GPU works for, from Windows' own counters (docs/FRAME-TIME.md). Run it on the
# desktop while the game is played in the headset: the game's log cannot see the streamer's share.
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\debug\gpu_share.ps1 -Seconds 60
#
# Reads "GPU Engine\Utilization Percentage" (what Task Manager shows) every -Every seconds, adds it
# up by program and engine (3D, Compute, Copy, VideoEncode ...) and prints the averages. It changes
# nothing and needs no administrator. 100 is one engine busy all the time; engines run side by side.
param([int]$Seconds = 60, [int]$Every = 2, [double]$Least = 0.3)
$sum = @{}
$samples = 0
$names = @{}
$until = (Get-Date).AddSeconds($Seconds)
Write-Output ("gpu share: from {0:HH:mm:ss} for {1} s (the game's log has the same clock)" -f (Get-Date), $Seconds)
while ((Get-Date) -lt $until) {
    try { $set = (Get-Counter '\GPU Engine(*)\Utilization Percentage' -ErrorAction Stop).CounterSamples }
    catch { $set = @() }   # an engine that went away between listing and reading
    if ($set.Count) {
        $samples++
        foreach ($c in $set) {
            if ($c.CookedValue -le 0) { continue }
            if ($c.InstanceName -notmatch 'pid_(\d+)_.*engtype_(.*)$') { continue }
            $id = [int]$Matches[1]; $engine = $Matches[2]
            if (-not $names.ContainsKey($id)) {
                $p = Get-Process -Id $id -ErrorAction SilentlyContinue
                $names[$id] = if ($p) { $p.ProcessName } else { "pid $id" }
            }
            $key = $names[$id] + '|' + $engine
            $sum[$key] = [double]$sum[$key] + $c.CookedValue
        }
    }
    Start-Sleep -Seconds $Every
}
if (-not $samples) { Write-Output 'gpu share: no counters'; exit 1 }
Write-Output ("gpu share: {0} samples; % of an engine on average:" -f $samples)
$sum.GetEnumerator() | ForEach-Object {
    $program, $engine = $_.Key -split '\|', 2
    [pscustomobject]@{ Program = $program; Engine = $engine; Percent = [math]::Round($_.Value / $samples, 1) }
} | Where-Object { $_.Percent -ge $Least } | Sort-Object Percent -Descending | Format-Table -AutoSize | Out-String -Width 120
