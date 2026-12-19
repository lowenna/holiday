powershell -NoProfile -Command "Get-ChildItem -Recurse -Include *.cpp,*.h,*.ini,*.py,*.cmd -Exclude maldives.h,NotoSansBold36.h,FreeSans7pt7b.h | Where-Object { $_.FullName -notmatch '\\\.pio\\|\\\.git\\' } | ForEach-Object { '===== FILE: ' + $_.FullName.Replace((Get-Location).Path + '\','') + ' ====='; Get-Content $_.FullName } | Out-File -Encoding utf8 ai_context.txt"
git add -A .
git commit -a -s -m "Auto-commit"
git push