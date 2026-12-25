@echo off
setlocal
cd /d "%~dp0"
start "OpenWorlds Server" /D "%~dp0Server" "%~dp0Server\OpenWorldsServer.exe"
start "" /D "%~dp0Client" "%~dp0Client\OpenWorlds.exe" --local "%~dp0Server\world.yaml"
