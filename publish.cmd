powershell -NoProfile -Command "$root = (Get-Location).Path; $files = @(Get-ChildItem -Path 'src\*','include\*' -File -Include *.cpp,*.h -Exclude maldives.h,NotoSansBold36.h,FreeSans7pt7b.h) + @(Get-ChildItem -Path $root -File -Include *.ini,*.py,*.cmd) + @(Get-ChildItem -Path 'scripts\*' -File -Include *.py -ErrorAction SilentlyContinue); $files | ForEach-Object { '===== FILE: ' + $_.FullName.Replace($root + '\','') + ' ====='; Get-Content $_.FullName } | Out-File -Encoding utf8 ai_context.txt"
git add -A .
git commit -a -s -m "Auto-commit"
git push