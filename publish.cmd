@echo off
setlocal enabledelayedexpansion

echo [1/4] Building AZ-Touch firmware...
pio run -e az-delivery-devkit-v4-com3
if errorlevel 1 (
    echo [ERROR] AZ-Touch build failed. Aborting publish.
    exit /b 1
)

echo [2/4] Building Waveshare 4.3C firmware...
pio run -e waveshare-43c-usb
if errorlevel 1 (
    echo [ERROR] Waveshare 4.3C build failed. Aborting publish.
    exit /b 1
)

echo [3/4] Regenerating ai_context.txt...
powershell -NoProfile -Command "$root = (Get-Location).Path; $files = @(Get-ChildItem -Path 'src\*','include\*' -File -Include *.c,*.cpp,*.h -Exclude maldives.h,NotoSansBold36.h,NotoSansBold48Digits.h,FreeSans7pt7b.h) + @(Get-ChildItem -Path $root -File -Include *.ini,*.py,*.cmd,*.md,*.txt -Exclude ai_context.txt) + @(Get-ChildItem -Path 'scripts\*' -File -Include *.py -ErrorAction SilentlyContinue); $files | ForEach-Object { '===== FILE: ' + $_.FullName.Replace($root + '\','') + ' ====='; Get-Content $_.FullName } | Out-File -Encoding utf8 ai_context.txt"

echo [4/4] Staging and committing to GitHub...
powershell -NoProfile -Command "[IO.File]::WriteAllText('README.md', ([IO.File]::ReadAllText('README.md') -replace '\r?\n', \"`r`n\"), (New-Object System.Text.UTF8Encoding $false))"
git add -A .

:: Use user-supplied message if given, otherwise build "Release v<FW_VERSION>: <changed files>"
set "USER_MSG=%*"
if not "%USER_MSG%"=="" (
    set "COMMIT_MSG=%USER_MSG%"
) else (
    for /f "usebackq delims=" %%M in (`powershell -NoProfile -EncodedCommand JAB2AGUAcgAgAD0AIAAoACgARwBlAHQALQBDAG8AbgB0AGUAbgB0ACAAJwBpAG4AYwBsAHUAZABlAFwAZgB3AF8AdgBlAHIAcwBpAG8AbgAuAGgAJwAgAHwAIABTAGUAbABlAGMAdAAtAFMAdAByAGkAbgBnACAAJwBGAFcAXwBWAEUAUgBTAEkATwBOACcAKQAgAC0AcwBwAGwAaQB0ACAAJwAiACcAKQBbADEAXQAKACQAYwBoAGEAbgBnAGUAZAAgAD0AIABAACgAZwBpAHQAIABkAGkAZgBmACAALQAtAGMAYQBjAGgAZQBkACAALQAtAG4AYQBtAGUALQBvAG4AbAB5ACAAfAAgAFcAaABlAHIAZQAtAE8AYgBqAGUAYwB0ACAAewAgACQAXwAgAC0AbgBvAHQAbQBhAHQAYwBoACAAJwBeACgAZgBpAHIAbQB3AGEAcgBlAC8AfABhAGkAXwBjAG8AbgB0AGUAeAB0AFwALgB0AHgAdAB8AGkAbgBjAGwAdQBkAGUALwBmAHcAXwB2AGUAcgBzAGkAbwBuAFwALgBoACkAJwAgAH0AKQAKAGkAZgAgACgAJABjAGgAYQBuAGcAZQBkAC4AQwBvAHUAbgB0ACAALQBnAHQAIAAwACkAIAB7AAoAIAAgACAAIAAkAHMAdQBtAG0AYQByAHkAIAA9ACAAKAAkAGMAaABhAG4AZwBlAGQAIAB8ACAAUwBlAGwAZQBjAHQALQBPAGIAagBlAGMAdAAgAC0ARgBpAHIAcwB0ACAANAApACAALQBqAG8AaQBuACAAJwAsACAAJwAKACAAIAAgACAAaQBmACAAKAAkAGMAaABhAG4AZwBlAGQALgBDAG8AdQBuAHQAIAAtAGcAdAAgADQAKQAgAHsAIAAkAHMAdQBtAG0AYQByAHkAIAArAD0AIAAnACAAKwAnACAAKwAgACgAJABjAGgAYQBuAGcAZQBkAC4AQwBvAHUAbgB0ACAALQAgADQAKQAgACsAIAAnACAAbQBvAHIAZQAnACAAfQAKACAAIAAgACAAVwByAGkAdABlAC0ATw10AHQAcAB1AHQAIAAoACcAUgBlAGwAZQBhAHMAZQAgAHYAJwAgACsAIAAkAHYAZQByACAAKwAgACcAOgAgACcAIAArACAAJABzAHUAbQBtAGEAcgB5ACkACgB9ACAAZQBsAHMAZQAgAHsACgAgACAAIAAgAFcAcgBpAHQAZQAtAE8AdQB0AHQAcAB1AHQAIAAoACcAUgBlAGwAZQBhAHMAZQAgAHYAJwAgACsAIAAkAHYAZQByACkACgB9AA==`) do set "COMMIT_MSG=%%M"
)

echo Commit message: "%COMMIT_MSG%"
git commit -s -m "%COMMIT_MSG%"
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
