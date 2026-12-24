# Generates meshes, materials and maps with the PMGenerate commandlet. -Only limits the groups, e.g. Materials,Life
param([string]$Only = '', [int]$TimeoutSec = 1800)
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory
$a = @("`"$UProject`"", '-run=PMGenerate', '-unattended', '-nopause', '-nosplash', '-NullRHI', '-stdout', '-FullStdOutLogOutput')
if ($Only) { $a += "-Only=$Only" }
$code = Invoke-Tool -File (Get-EditorExe -Cmd) -Arguments $a -Name 'generate' -TimeoutSec $TimeoutSec
$log = Join-Path $LogDir 'generate.log'
# The engine turns ANY logged error (even an unrelated missing cvar) into exit 1, so trust the generator's own verdict.
if ($code -eq 1 -and (Select-String $log -Pattern 'PMGenerate: finished with 0 errors' -Quiet)) { $code = 0 }
elseif ($code -eq 0 -and -not (Select-String $log -Pattern 'PMGenerate: finished with 0 errors' -Quiet)) { $code = 1 }
if ($code -ne 0) { Show-LogErrors $log } else { Select-String $log -Pattern 'PMGenerate:' | ForEach-Object { $_.Line } }
exit $code
