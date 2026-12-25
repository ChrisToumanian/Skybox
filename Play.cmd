@echo off
setlocal
cd /d "%~dp0"
start "Skybox Server" /D "%~dp0Server" "%~dp0Server\SkyboxServer.exe"
start "" /D "%~dp0Client" "%~dp0Client\Skybox.exe" --local "%~dp0Server\world.yaml"
