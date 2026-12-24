# Runs automation tests in one headless editor and verifies the JSON report (a crash or an empty run is a failure).
param([string]$Filter = 'Megademo', [int]$TimeoutSec = 900)
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory
$out = Join-Path $ProjectRoot 'Reports\tests'
$json = Join-Path $out 'index.json'
if (Test-Path $json) { Remove-Item $json }
$a = @("`"$UProject`"", '-unattended', '-nopause', '-nosplash', '-NullRHI', '-nosound', '-stdout', '-FullStdOutLogOutput',
       "`"-ExecCmds=Automation RunTests $Filter;Quit`"", "`"-ReportExportPath=$out`"")
$code = Invoke-Tool -File (Get-EditorExe -Cmd) -Arguments $a -Name 'test' -TimeoutSec $TimeoutSec
if (-not (Test-Path $json)) { Write-Host 'No test report was written.'; Show-LogErrors (Join-Path $LogDir 'test.log'); exit 1 }
$r = Get-Content $json -Raw | ConvertFrom-Json
foreach ($t in $r.tests) {
    Write-Host ("[{0}] {1}" -f $t.state, $t.fullTestPath)
    $t.entries | Where-Object { $_.event.type -eq 'Error' } | ForEach-Object { Write-Host "    $($_.event.message)" }
}
$ran = @($r.tests).Count
Write-Host "succeeded $($r.succeeded + $r.succeededWithWarnings) / failed $($r.failed) / not run $($r.notRun)"
if ($code -ne 0 -or $ran -eq 0 -or $r.failed -gt 0 -or $r.notRun -gt 0) { exit 1 }
exit 0
