# Builds with UnrealBuildTool.
param([ValidateSet('Editor', 'Game')][string]$Target = 'Editor',
      [ValidateSet('Development', 'Shipping', 'DebugGame')][string]$Configuration = 'Development',
      [int]$TimeoutSec = 3600)
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory -CommitGB 8
$ue = Get-Unreal
$name = if ($Target -eq 'Editor') { 'ProceduralMegademoEditor' } else { 'ProceduralMegademo' }
$bat = Join-Path $ue.Root 'Engine\Build\BatchFiles\Build.bat'
$code = Invoke-Tool -File $bat -Name "build-$Target-$Configuration" -TimeoutSec $TimeoutSec `
    -Arguments @($name, 'Win64', $Configuration, "-Project=`"$UProject`"", '-WaitMutex', '-NoHotReload')
$log = Join-Path $LogDir "build-$Target-$Configuration.log"
if ($code -ne 0) { Show-LogErrors $log; Get-Content $log -Tail 8 } else { Get-Content $log -Tail 3 }
exit $code
