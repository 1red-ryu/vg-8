# Puts the plugins of this folder into the VST3 folder. The versions that were there go to ready\previous.
$from = $PSScriptRoot
$to = Join-Path $env:CommonProgramFiles 'VST3'
# what is there already in the same version stays as it is
$new = @(Get-ChildItem -LiteralPath $from -Directory -Filter '*.vst3' | Where-Object {
    $a = Join-Path $_.FullName "Contents\x86_64-win\$($_.Name)"; $b = Join-Path $to "$($_.Name)\Contents\x86_64-win\$($_.Name)"
    -not (Test-Path -LiteralPath $b) -or (Get-FileHash -LiteralPath $a).Hash -ne (Get-FileHash -LiteralPath $b).Hash })
if (-not $new.Count) { Write-Host 'Everything is up to date.'; exit 0 }
# what a DAW has open is left as it is, the others are installed
$busy = @($new | Where-Object {
    $dll = Join-Path $to "$($_.Name)\Contents\x86_64-win\$($_.Name)"
    if (-not (Test-Path -LiteralPath $dll)) { return $false }
    try { $f = [IO.File]::Open($dll, 'Open', 'ReadWrite', 'None'); $f.Close(); $false } catch { $true } })
$new = @($new | Where-Object { $busy.Name -notcontains $_.Name })
$old = Join-Path $from ('previous\' + (Get-Date -Format 'yyyy-MM-dd HH-mm-ss'))
foreach ($p in $new) {
    $dst = Join-Path $to $p.Name
    if (Test-Path -LiteralPath $dst) { New-Item -ItemType Directory -Force $old | Out-Null; Copy-Item -LiteralPath $dst -Destination $old -Recurse -ErrorAction Stop }
    Copy-Item -LiteralPath $p.FullName -Destination $to -Recurse -Force -ErrorAction Stop
    $a = (Get-FileHash -LiteralPath (Join-Path $p.FullName "Contents\x86_64-win\$($p.Name)")).Hash
    $b = (Get-FileHash -LiteralPath (Join-Path $dst "Contents\x86_64-win\$($p.Name)")).Hash
    if ($a -eq $b) { Write-Host "Installed $($p.Name)" } else { Write-Host "FAILED: $($p.Name)"; exit 1 }
}
if ($busy.Count) { Write-Host "Not installed, in use or not writable: $($busy.Name -join ', '). Close FL Studio (or the other DAW) and run this again."; exit 1 }
