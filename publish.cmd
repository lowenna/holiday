@echo off
setlocal enabledelayedexpansion
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyy.MM.dd.HHmm"') do set "FW_VERSION_OVERRIDE=%%i"

echo [1/5] Building AZ-Touch firmware v%FW_VERSION_OVERRIDE%...
pio run -e az-delivery-devkit-v4-com3
if errorlevel 1 (
    echo [ERROR] AZ-Touch build failed. Aborting publish.
    exit /b 1
)

echo [2/5] Building Waveshare 4.3C firmware...
pio run -e waveshare-43c-usb
if errorlevel 1 (
    echo [ERROR] Waveshare 4.3C build failed. Aborting publish.
    exit /b 1
)

echo [3/5] Building countdown-tool.exe...
call "%~dp0tools\build_tool.cmd"
if errorlevel 1 (
    echo [ERROR] countdown-tool.exe build failed. Aborting publish.
    exit /b 1
)

echo [4/5] Regenerating ai_context.txt...
powershell -NoProfile -Command "$root = (Get-Location).Path; $files = @(Get-ChildItem -Path 'src\*','include\*' -File -Include *.c,*.cpp,*.h -Exclude maldives.h,NotoSansBold36.h,NotoSansBold48Digits.h,NotoSansBold88Digits.h,NotoSansBold24Full.h,FreeSans7pt7b.h) + @(Get-ChildItem -Path ($root + '\*') -File -Include *.ini,*.py,*.cmd,*.md,*.txt -Exclude ai_context.txt) + @(Get-ChildItem -Path 'scripts\*' -File -Include *.py -ErrorAction SilentlyContinue) + @(Get-ChildItem -Path 'tools\*' -File -Include *.cs,*.cmd,*.py,*.csproj -ErrorAction SilentlyContinue); $files | ForEach-Object { '===== FILE: ' + $_.FullName.Replace($root + '\','') + ' ====='; Get-Content $_.FullName } | Out-File -Encoding utf8 ai_context.txt"

echo [5/5] Staging and committing to GitHub...
powershell -NoProfile -Command "[IO.File]::WriteAllText('README.md', ([IO.File]::ReadAllText('README.md') -replace '\r?\n', \"`r`n\"), (New-Object System.Text.UTF8Encoding $false))"
git add -A .

set "MSG_FILE=%TEMP%\holiday_commit_msg.txt"
set "USER_MSG=%*"
if not "%USER_MSG%"=="" (
    >"%MSG_FILE%" echo %USER_MSG%
) else (
    python scripts\make_commit_msg.py "%MSG_FILE%"
)

set /p COMMIT_MSG=<"%MSG_FILE%"
echo Commit message: "%COMMIT_MSG%"
git commit -s -F "%MSG_FILE%"
del "%MSG_FILE%" >nul 2>&1
if errorlevel 1 (
    echo [WARN] Nothing new to commit or git commit failed.
    exit /b 1
)

git push
if errorlevel 1 (
    echo [ERROR] git push failed.
    exit /b 1
)

echo [OK] Published "%COMMIT_MSG%" to GitHub.
exit /b 0