# Drives the running app with real key and pointer events. -Exe tests a packaged build instead of the project.
param([string]$Exe = '', [int]$Width = 1920, [int]$Height = 1080, [int]$TimeoutSec = 400)
. "$PSScriptRoot\lib\Common.ps1"
if (-not $Exe) { Assert-Memory }
$dir = Join-Path $ProjectRoot 'Reports\selftest'; New-Item -ItemType Directory -Force $dir | Out-Null
$report = Join-Path $dir 'report.txt'; if (Test-Path $report) { Remove-Item $report }
$a = @('-RenderOffscreen', '-unattended', '-nosplash', '-windowed', "-ResX=$Width", "-ResY=$Height", '-ForceRes', '-PMSelfTest', "`"-PMReport=$report`"", "`"-PMShotDir=$dir`"")
if ($Exe) { $file = $Exe } else { $file = Get-EditorExe -Cmd; $a = @("`"$UProject`"", '-game', '-stdout', '-FullStdOutLogOutput') + $a }
$code = Invoke-Tool -File $file -Arguments $a -Name 'selftest' -TimeoutSec $TimeoutSec
if (-not (Test-Path $report)) { Write-Host 'The app did not finish its self test.'; Show-LogErrors (Join-Path $LogDir 'selftest.log'); exit 1 }
Get-Content $report
if ((Get-Content $report -Raw) -match 'FAIL') { exit 1 }
exit 0
