# The same as try.sh, for Windows. Usage: try.ps1 PACKAGE PICTURE
param($Package, $Picture)
$ErrorActionPreference = 'Stop'
$folder = Join-Path $env:RUNNER_TEMP 'Игра'
Expand-Archive $Package $folder
Get-ChildItem $folder -Recurse -File | ForEach-Object FullName
$program = (Get-ChildItem $folder -Recurse -Filter general.exe).FullName
$needed = & dumpbin /nologo /dependents $program | Select-String '\.dll'
$needed
if ($needed -match 'vcruntime|msvcp|ssl|crypto|SDL|wx') { throw 'needs libraries that other computers do not have' }
$env:SDL_AUDIO_DRIVER = 'dummy'
$game = Start-Process $program -PassThru
Start-Sleep 8
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$image = New-Object System.Drawing.Bitmap $area.Width, $area.Height
[System.Drawing.Graphics]::FromImage($image).CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
$image.Save((Join-Path (Get-Location) $Picture))
if ($game.HasExited) { throw "the game has closed, code $($game.ExitCode)" }
Stop-Process $game
'The game runs.'
