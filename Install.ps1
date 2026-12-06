#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'

if (Get-Process obs64 -ErrorAction SilentlyContinue) {
    throw 'Close OBS before installing or updating InputUI.'
}

$downloads = (New-Object -ComObject Shell.Application).NameSpace('shell:Downloads').Self.Path
if (!$downloads -or !(Test-Path -LiteralPath $downloads -PathType Container)) {
    throw 'Windows did not return a valid Downloads folder.'
}

$overlay = Join-Path $downloads 'OBS\InputUI'
$plugin = Join-Path $env:ProgramData 'obs-studio\plugins\InputUI'
$bin = Join-Path $plugin 'bin\64bit'
$config = Join-Path $overlay 'InputUI.config.json'
$assets = 'InputUI.html', 'Keyboard.html', 'OverlayConfig.js', 'README.md'
foreach ($name in ($assets + @('InputUI.dll', 'InputUI.config.json'))) {
    if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot $name) -PathType Leaf)) {
        throw "Extract the complete release ZIP before installing. Missing file: $name"
    }
}

$null = New-Item -ItemType Directory -Force -Path $overlay, $bin, (Join-Path $plugin 'data\locale')
foreach ($name in $assets) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $overlay -Force
}
if (!(Test-Path -LiteralPath $config)) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'InputUI.config.json') -Destination $config
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'InputUI.dll') -Destination $bin -Force

Write-Host "InputUI is installed. Open OBS and use the Browser Source URLs in $overlay\README.md."
