@echo off
setlocal
cd /d "%~dp0"
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++17 /EHsc /W4 /O2 /MT /LD InputUI-OBS.cpp /link /OUT:InputUI.dll user32.lib ws2_32.lib shell32.lib ole32.lib uuid.lib
