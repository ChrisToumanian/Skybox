# Prepare the optional PC VR runtime loader before building a portable client.
# Normal desktop builds and tests do not need a network connection for OpenXR.
param([string]$BuildDirectory = (Join-Path $PSScriptRoot '..\build'))
$ErrorActionPreference = 'Stop'
$cache = Join-Path $BuildDirectory 'openxr'
New-Item -ItemType Directory -Force -Path $cache | Out-Null
$zip = Join-Path $cache 'loader.zip'
if (!(Test-Path -LiteralPath $zip)) {
    Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/download/release-1.1.65/openxr_loader_windows-1.1.65.zip' -OutFile $zip
}
if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne '859d7de35b7a968112db770b09ed8bddeed3cb16fd8ae070643a857676bea6fd') {
    throw "Unexpected OpenXR SDK checksum. Check $zip."
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$folder = Join-Path $cache 'sdk\x64\bin'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$file = Join-Path $folder 'openxr_loader.dll'
$archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $zip).Path)
try {
    $entry = $archive.GetEntry('x64/bin/openxr_loader.dll')
    if (!$entry) { throw 'Khronos x64 loader missing from package.' }
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, [IO.Path]::GetFullPath($file), $true)
} finally {
    $archive.Dispose()
}
Write-Host "OpenXR loader prepared for cmake --install in $BuildDirectory"
