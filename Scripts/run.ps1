# Starts the demo in a window from the uncooked project.
param([double]$Start = 0, [int]$Width = 1920, [int]$Height = 1080, [ValidateSet('Low', 'Medium', 'High', 'Ultra')][string]$Quality = 'High')
. "$PSScriptRoot\lib\Common.ps1"
Assert-Memory
Start-Process (Get-EditorExe) -ArgumentList @("`"$UProject`"", '-game', '-windowed', "-ResX=$Width", "-ResY=$Height", "-PMStart=$Start", "-PMQuality=$Quality")
