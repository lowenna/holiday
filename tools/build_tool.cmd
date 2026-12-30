@echo off
setlocal
cd /d "%~dp0.."
set "CSC=C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" (
    echo [ERROR] Could not find csc.exe
    exit /b 1
)
set "ICON_ARG="
if exist "tools\countdown-tool.ico" set "ICON_ARG=/win32icon:tools\countdown-tool.ico"

if exist "countdown-tool.old.exe" del /f /q "countdown-tool.old.exe" >nul 2>&1
if exist "countdown-tool.new.exe" del /f /q "countdown-tool.new.exe" >nul 2>&1

echo Compiling countdown-tool.exe...
"%CSC%" /nologo /target:winexe /optimize+ %ICON_ARG% /out:countdown-tool.new.exe /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.Net.Http.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll tools\CountdownTool*.cs
if errorlevel 1 (
    echo [ERROR] Build failed!
    exit /b 1
)

if exist "countdown-tool.exe" (
    move /y "countdown-tool.exe" "countdown-tool.old.exe" >nul 2>&1
)
move /y "countdown-tool.new.exe" "countdown-tool.exe" >nul
if errorlevel 1 (
    echo [ERROR] Could not replace countdown-tool.exe!
    exit /b 1
)
if exist "countdown-tool.old.exe" del /f /q "countdown-tool.old.exe" >nul 2>&1

echo [OK] Built countdown-tool.exe successfully!