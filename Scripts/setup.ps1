# First-time setup: check the environment, build the editor target, generate every asset.
& "$PSScriptRoot\doctor.ps1"; if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$PSScriptRoot\build.ps1"; if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$PSScriptRoot\generate.ps1"; exit $LASTEXITCODE
