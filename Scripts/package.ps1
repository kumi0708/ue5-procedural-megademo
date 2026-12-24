# Cooks and packages a standalone Windows build into Packaged\.
param([ValidateSet('Development', 'Shipping')][string]$Configuration = 'Shipping', [int]$TimeoutSec = 7200)
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory
$uat = Join-Path (Get-Unreal).Root 'Engine\Build\BatchFiles\RunUAT.bat'
$dir = Join-Path $ProjectRoot 'Packaged'
$code = Invoke-Tool -File $uat -Name 'package' -TimeoutSec $TimeoutSec -Arguments @('BuildCookRun', "-project=`"$UProject`"", '-noP4', '-platform=Win64',
    "-clientconfig=$Configuration", '-build', '-cook', '-stage', '-pak', '-archive', "-archivedirectory=`"$dir`"", '-unattended', '-utf8output')
if ($code -ne 0) { Show-LogErrors (Join-Path $LogDir 'package.log') }
exit $code
