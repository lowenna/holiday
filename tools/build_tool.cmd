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
echo Compiling countdown-tool.exe...
"%CSC%" /nologo /target:winexe /optimize+ %ICON_ARG% /out:countdown-tool.exe /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.Net.Http.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Management.dll tools\CountdownTool*.cs
if errorlevel 1 (
    echo [ERROR] Build failed!
    exit /b 1
)
echo [OK] Built countdown-tool.exe successfully!
