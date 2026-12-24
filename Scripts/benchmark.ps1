# Measures one chapter (0 Origin, 1 Genesis, 2 Life, 3 Civilization, 4 Collapse, 5 Beyond, 6 Return, 7 Generation mode, 8 the whole show at real speed). Each quality digit (0 Low .. 3 Ultra) takes about 16 s. -Exe measures the packaged app.
# -Window presents to a real window, as a visitor sees it; the default renders offscreen and disturbs nobody.
# Other programs on the GPU spoil the numbers, so their load is sampled first and written next to the result.
param([string]$Exe = '', [string]$Qualities = '0123', [ValidateRange(0,8)][int]$Chapter = 2, [int]$Width = 1920, [int]$Height = 1080, [switch]$Profile, [switch]$DynamicResolution, [switch]$Window, [int]$WaitIdleSec = 0, [int]$TimeoutSec = 420)
. "$PSScriptRoot\lib\Common.ps1"
if (-not $Exe) { Assert-Memory }
$dir = Join-Path $ProjectRoot 'Reports\benchmark'; New-Item -ItemType Directory -Force $dir | Out-Null
$csv = Join-Path $dir 'latest.csv'; if (Test-Path $csv) { Remove-Item $csv }
function Get-GpuLoad { $s = 1..5 | ForEach-Object { [int](& nvidia-smi --query-gpu=utilization.gpu --format=csv,noheader,nounits); Start-Sleep -Milliseconds 600 }; ($s | Measure-Object -Average).Average }
$until = (Get-Date).AddSeconds($WaitIdleSec)
do { $before = Get-GpuLoad } while ($before -gt 15 -and (Get-Date) -lt $until)
if ($WaitIdleSec -and $before -gt 15) { Write-Host ("GPU still {0:n0}% busy with other programs; not measured." -f $before); exit 3 }
$a = @('-unattended', '-nosplash', '-nosound', '-windowed', "-ResX=$Width", "-ResY=$Height", '-ForceRes', "-PMBench=$Qualities", "-PMBenchChapter=$Chapter", "`"-PMReport=$csv`"", '-ExecCmds="r.VSync 0,t.MaxFPS 0"')
if (-not $Window) { $a += '-RenderOffscreen' }
if ($Profile) { $a += '-PMProfile' }
if ($DynamicResolution) { $a += '-PMDynRes' }
if ($Exe) { $file = $Exe } else { $file = Get-EditorExe -Cmd; $a = @("`"$UProject`"", '-game', '-stdout', '-FullStdOutLogOutput') + $a }
$code = Invoke-Tool -File $file -Arguments $a -Name 'benchmark' -TimeoutSec $TimeoutSec
$after = Get-GpuLoad
if (-not (Test-Path $csv)) { Write-Host 'No result.'; Show-LogErrors (Join-Path $LogDir 'benchmark.log'); exit 1 }
$note = "# chapter $Chapter, {0} {1}x{2}, GPU load from other programs: before {3:n0}%, after {4:n0}%" -f (Get-Date -Format s), $Width, $Height, $before, $after
if ([Math]::Max($before, $after) -gt 15) { $note += ' ** NOT A CLEAN MEASUREMENT **' }
Add-Content (Join-Path $dir 'history.csv') (@($note) + (Get-Content $csv)) -Encoding utf8
$note; Get-Content $csv
if ($Profile -and (Get-Command python -ErrorAction SilentlyContinue)) { $env:PYTHONIOENCODING = 'utf8'; & python (Join-Path $PSScriptRoot 'lib\gpu_passes.py') (Join-Path $LogDir 'benchmark.log') 14 }
exit 0
