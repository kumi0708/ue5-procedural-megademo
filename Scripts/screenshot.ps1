# Captures time:view pairs in ONE offscreen GPU session, e.g. -Shots '60:cam,60:front,72:belly'
param([Parameter(Mandatory)][string]$Shots, [string]$Out = 'Reports\shots', [int]$Width = 1920, [int]$Height = 1080,
      [string]$Quality = 'High', [int]$TimeoutSec = 900)
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory
$dir = [IO.Path]::GetFullPath((Join-Path $ProjectRoot $Out))
New-Item -ItemType Directory -Force $dir | Out-Null
$began = Get-Date
$a = @("`"$UProject`"", '-game', '-RenderOffscreen', '-unattended', '-nosplash', '-nosound', '-windowed', "-ResX=$Width", "-ResY=$Height", '-ForceRes',
       "-PMShots=$Shots", "`"-PMShotDir=$dir`"", "-PMQuality=$Quality", '-stdout', '-FullStdOutLogOutput')
$code = Invoke-Tool -File (Get-EditorExe -Cmd) -Arguments $a -Name 'screenshot' -TimeoutSec $TimeoutSec
$want = ($Shots -split ',').Count
$made = @(Get-ChildItem $dir -Filter *.png | Where-Object { $_.LastWriteTime -ge $began })
$made | ForEach-Object { Write-Host "$($_.FullName) ($([math]::Round($_.Length/1KB)) KB)" }
$bad = @(Select-String (Join-Path $LogDir 'screenshot.log') -Pattern 'LogMegademo: Error' | ForEach-Object { $_.Line })
if ($bad.Count) { $bad; exit 1 }
if ($code -ne 0 -or $made.Count -lt $want) { Write-Host "Expected $want shots, got $($made.Count)"; Show-LogErrors (Join-Path $LogDir 'screenshot.log'); exit 1 }
exit 0
