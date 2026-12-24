# Shared helpers. ASCII only: Windows PowerShell 5.1 misreads UTF-8 without a BOM.
$ErrorActionPreference = 'Stop'
$script:ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$script:UProject = Join-Path $ProjectRoot 'ProceduralMegademo.uproject'
$script:LogDir = Join-Path $ProjectRoot 'Reports\logs'
if (-not (Test-Path $LogDir)) { New-Item -ItemType Directory -Force $LogDir | Out-Null }

function Get-UnrealInstall {
    # Every candidate is validated: leftover folders from uninstalled engines are common.
    $dirs = @()
    if ($env:UE_ROOT) { $dirs += $env:UE_ROOT }
    $key = 'HKLM:\SOFTWARE\EpicGames\Unreal Engine'
    if (Test-Path $key) {
        Get-ChildItem $key | ForEach-Object {
            $d = (Get-ItemProperty $_.PSPath).InstalledDirectory
            if ($d) { $dirs += $d }
        }
    }
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -match '^UE_' } | ForEach-Object { $dirs += $_.InstallLocation }
    }
    $builds = 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds'
    if (Test-Path $builds) {
        (Get-ItemProperty $builds).PSObject.Properties | Where-Object { $_.Name -notmatch '^PS' } |
            ForEach-Object { $dirs += $_.Value }
    }
    $found = @()
    foreach ($d in ($dirs | Select-Object -Unique)) {
        $ver = Join-Path $d 'Engine\Build\Build.version'
        $cmd = Join-Path $d 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
        $bat = Join-Path $d 'Engine\Build\BatchFiles\Build.bat'
        if ((Test-Path $ver) -and (Test-Path $cmd) -and (Test-Path $bat)) {
            $v = Get-Content $ver -Raw | ConvertFrom-Json
            $found += [pscustomobject]@{
                Root = $d
                Version = [version]("{0}.{1}.{2}" -f $v.MajorVersion, $v.MinorVersion, $v.PatchVersion)
                FromEnv = ($d -eq $env:UE_ROOT)
            }
        }
    }
    $found | Where-Object { $_.Version.Major -eq 5 } |
        Sort-Object @{e = 'FromEnv'; Descending = $true }, @{e = 'Version'; Descending = $true }
}

function Get-Unreal {
    $all = @(Get-UnrealInstall)
    if ($all.Count -eq 0) { throw 'No usable Unreal Engine 5 install found. Install one or set UE_ROOT.' }
    $want = (Get-Content $UProject -Raw | ConvertFrom-Json).EngineAssociation
    $match = $all | Where-Object { $_.FromEnv -or ("{0}.{1}" -f $_.Version.Major, $_.Version.Minor) -eq $want } | Select-Object -First 1
    if ($match) { return $match }
    Write-Warning "UE $want not found; using $($all[0].Version)"
    return $all[0]
}

function Invoke-Tool {
    # Runs a process with a log file, a timeout and a returned exit code (124 = timed out).
    param([string]$File, [string[]]$Arguments, [string]$Name, [int]$TimeoutSec = 1800, [switch]$Quiet)
    $log = Join-Path $LogDir "$Name.log"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $p = Start-Process -FilePath $File -ArgumentList $Arguments -PassThru -NoNewWindow `
        -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    $null = $p.Handle   # keeps ExitCode readable in PowerShell 5.1
    if (-not $p.WaitForExit($TimeoutSec * 1000)) {
        & taskkill.exe /PID $p.Id /T /F | Out-Null
        Write-Host "[$Name] TIMEOUT after $TimeoutSec s. Log: $log"
        return 124
    }
    $p.WaitForExit()
    if (-not $Quiet) { Write-Host ("[{0}] exit {1} in {2:n1}s. Log: {3}" -f $Name, $p.ExitCode, $sw.Elapsed.TotalSeconds, $log) }
    return $p.ExitCode
}

function Show-LogErrors {
    param([string]$Path, [int]$Max = 30)
    if (Test-Path $Path) {
        Select-String -Path $Path -Pattern '(: |^)(fatal )?error( [A-Z]+\d+)?:|Error:|Fatal|Unhandled Exception|LNK\d{4}' |
            Select-Object -First $Max | ForEach-Object { $_.Line.Trim() }
    }
}

function Assert-Memory {
    # Launching the engine without headroom can take other programs down with it, so refuse instead (exit 3).
    # Commit is what crashes programs; low RAM only causes paging, so give a RAM dip up to 90 s to pass.
    param([double]$CommitGB = 7, [double]$RamGB = 2)
    $until = (Get-Date).AddSeconds(90)
    while ((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB -lt $RamGB -and (Get-Date) -lt $until) { Start-Sleep 3 }
    $os = Get-CimInstance Win32_OperatingSystem
    $commit = $os.FreeVirtualMemory / 1MB; $ram = $os.FreePhysicalMemory / 1MB
    if ($env:PM_SKIP_MEMORY_CHECK -ne '1' -and ($commit -lt $CommitGB -or $ram -lt $RamGB)) {
        Write-Host ("Not enough free memory: RAM {0:n1} GB (need {1}), commit {2:n1} GB (need {3}). Close other programs and retry." -f $ram, $RamGB, $commit, $CommitGB)
        exit 3
    }
}

function Get-EditorExe { param([switch]$Cmd)
    $n = if ($Cmd) { 'UnrealEditor-Cmd.exe' } else { 'UnrealEditor.exe' }
    Join-Path (Get-Unreal).Root "Engine\Binaries\Win64\$n"
}
