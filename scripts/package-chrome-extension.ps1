param(
    [Parameter(Mandatory = $true)]
    [string]$Destination
)

$ErrorActionPreference = 'Stop'
$extension = Join-Path $PSScriptRoot '../browser_extension'
$files = @(
    'manifest.json', 'background.js', 'popup.html', 'popup.js', 'stream-label.js',
    'icon-16.png', 'icon-32.png', 'icon-48.png', 'icon-128.png'
)
$paths = foreach ($file in $files) { Join-Path $extension $file }
Compress-Archive -LiteralPath $paths -DestinationPath $Destination -Force
