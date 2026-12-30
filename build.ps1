param([string]$Destination = "$PSScriptRoot\dist\Skybox-0.22.0", [switch]$SkipInstall)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (!$cmake) {
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
}
if (!(Test-Path -LiteralPath $cmake)) { throw 'Install CMake and Visual Studio C++ build tools first.' }
function Invoke-CheckedCMake {
    & $cmake @args
    if ($LASTEXITCODE) { throw "CMake failed: $args" }
}
New-Item -ItemType Directory -Force -Path build | Out-Null
$file = 'python-3.14.11-embed-amd64.zip'
if (!(Test-Path "build\$file")) {
    Invoke-WebRequest -UseBasicParsing -Uri "https://www.python.org/ftp/python/3.14.11/$file" -OutFile "build\$file"
}
if ((Get-FileHash -Algorithm SHA256 "build\$file").Hash -ne '52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964') {
    throw "Python runtime checksum mismatch. Check build\$file."
}
Expand-Archive -LiteralPath "build\$file" -DestinationPath build\python -Force
foreach ($folder in Get-ChildItem -LiteralPath server/assets -Directory) {
    if (!(Test-Path -LiteralPath "$($folder.FullName)/asset.json")) { continue }
    $manifest = Get-Content -Raw -LiteralPath "$($folder.FullName)/asset.json" | ConvertFrom-Json
    $name = if ($manifest.kind -eq 'critter') { $manifest.name.Replace(' ','-') }
    elseif ($folder.Name -eq 'tv') { 'CRT-TV' } else {
        [Globalization.CultureInfo]::InvariantCulture.TextInfo.ToTitleCase($folder.Name)
    }
    & .\build\python\python.exe tools/pack.py $folder.FullName "build/assets/$name.skypack"
    if ($LASTEXITCODE) { throw 'Asset packaging failed.' }
}
& .\build\python\python.exe tools/venice.py build/assets
if ($LASTEXITCODE) { throw 'Venetian collection packaging failed.' }
& .\build\python\python.exe -B tools/manhattan.py build --packs-only
if ($LASTEXITCODE) { throw 'City collection packaging failed.' }
& .\build\python\python.exe -B tools/starters.py build --packs-only
if ($LASTEXITCODE) { throw 'Starter collection packaging failed.' }
& .\build\python\python.exe -B tools/brutalist.py build
if ($LASTEXITCODE) { throw 'Brutalism packaging failed.' }
& .\build\python\python.exe -B tools/entertainment.py build
if ($LASTEXITCODE) { throw 'Entertainment packaging failed.' }
& .\build\python\python.exe -B tools/salvage.py build/assets
if ($LASTEXITCODE) { throw 'Salvage Yard packaging failed.' }
Invoke-CheckedCMake -S . -B build -G 'Visual Studio 17 2022' -A x64
Invoke-CheckedCMake --build build --config Release
& (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE) { throw 'Tests failed.' }
if (!$SkipInstall) {
    Invoke-CheckedCMake --install build --config Release --prefix $Destination --component Unspecified
    # Keep edited settings, custom packs and intentionally removed assets intact.
    if (!(Test-Path "$Destination\world.yaml")) {
        Invoke-CheckedCMake --install build --config Release --prefix $Destination --component Example
    }
    Write-Host "Ready: $Destination\Skybox.exe and SkyboxServer.exe"
}
