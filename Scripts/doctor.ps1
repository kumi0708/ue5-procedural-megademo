# Detects the toolchain and checks prerequisites. Exit 0 = ready, 1 = something required is missing.
. "$PSScriptRoot\lib\Common.ps1"
$report = [ordered]@{ Date = (Get-Date -Format s) }
$fail = @()
function Add-Check($name, $ok, $detail, $required = $true) {
    $tag = if ($ok) { 'OK  ' } elseif ($required) { 'FAIL' } else { 'WARN' }
    Write-Host "[$tag] $name : $detail"
    if (-not $ok -and $required) { $script:fail += $name }
    $script:report[$name] = "$detail"
}
$ue = $null
try { $ue = Get-Unreal } catch { }
Add-Check 'UnrealEngine' ($null -ne $ue) $(if ($ue) { "$($ue.Version) at $($ue.Root)" } else { 'not found' })

$vsw = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$tools = @()
if (Test-Path $vsw) {
    & $vsw -all -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | ForEach-Object {
        Get-ChildItem (Join-Path $_ 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue | ForEach-Object {
            $cl = Join-Path $_.FullName 'bin\Hostx64\x64\cl.exe'
            if (Test-Path $cl) {
                $pv = [version](Get-Item $cl).VersionInfo.ProductVersion
                $tools += [version]"$($pv.Major).$($pv.Minor).$($pv.Build)"
            }
        }
    }
}
$usable = $tools
if ($ue) {
    $sdkJson = Join-Path $ue.Root 'Engine\Config\Windows\Windows_SDK.json'
    if (Test-Path $sdkJson) {
        $j = Get-Content $sdkJson -Raw | ConvertFrom-Json
        $usable = $tools | Where-Object {
            $t = $_; $bad = $t -lt [version]$j.MinimumVisualCppVersion
            foreach ($r in $j.BannedVisualCppVersions) {
                $a, $b = $r -split '-'
                if ($t -ge [version]$a -and $t -le [version]$b) { $bad = $true }
            }
            -not $bad
        }
    }
}
Add-Check 'MSVC' (@($usable).Count -gt 0) "usable: $($usable -join ', ') / installed: $($tools -join ', ')"
$sdkDir = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
$sdks = @(Get-ChildItem $sdkDir -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^10\.' } | ForEach-Object { $_.Name })
Add-Check 'WindowsSDK' ($sdks.Count -gt 0) ($sdks -join ', ')
$gpus = @(Get-CimInstance Win32_VideoController | ForEach-Object { "$($_.Name) ($($_.DriverVersion))" })
Add-Check 'GPU' ($gpus.Count -gt 0) ($gpus -join ' / ')
$ram = [math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
Add-Check 'RAM' ($ram -ge 15) "$ram GB" $false
$free = [math]::Round((Get-PSDrive (Split-Path $ProjectRoot -Qualifier).TrimEnd(':')).Free / 1GB)
Add-Check 'Disk' ($free -ge 30) "$free GB free on the project drive"
$report | ConvertTo-Json | Out-File (Join-Path $ProjectRoot 'Reports\environment.json') -Encoding utf8
if ($fail.Count) { Write-Host "Missing: $($fail -join ', ')"; exit 1 }
Write-Host 'Environment ready.'; exit 0
