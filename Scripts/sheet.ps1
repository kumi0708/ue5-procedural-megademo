# Puts several captures side by side for review, e.g. -Shots 't001.70_cam,t003.50_cam' -Columns 2
param([Parameter(Mandatory)][string]$Shots, [string]$Dir = 'Reports\shots', [int]$Columns = 2, [int]$CellWidth = 960, [string]$Name = 'sheet')
Add-Type -AssemblyName System.Drawing
$root = Join-Path (Split-Path $PSScriptRoot) $Dir
$list = @($Shots -split ',' | Where-Object { $_ })
$h = [int]($CellWidth * 9 / 16); $rows = [math]::Ceiling($list.Count / $Columns)
$sheet = New-Object Drawing.Bitmap ($CellWidth * $Columns), ($h * $rows)
$g = [Drawing.Graphics]::FromImage($sheet); $g.InterpolationMode = 'HighQualityBicubic'
for ($i = 0; $i -lt $list.Count; ++$i) {
    $img = [Drawing.Image]::FromFile((Join-Path $root "$($list[$i]).png"))
    $g.DrawImage($img, ($i % $Columns) * $CellWidth, [math]::Floor($i / $Columns) * $h, $CellWidth, $h); $img.Dispose()
}
$out = Join-Path $root "$Name.png"; $sheet.Save($out); $g.Dispose(); $sheet.Dispose(); $out
