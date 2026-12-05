@echo off
cd /d "%~dp0"
where git >nul 2>nul || (echo Git is not installed. Get it from https://git-scm.com/download/win & pause & exit /b 1)
if not exist .git git init -b main
git config user.name GiladGlo
git config user.email 52426313+GiladGlo@users.noreply.github.com
git add -A
git commit -q -F tools\commit_msg.txt
git remote get-url origin >nul 2>nul || git remote add origin https://github.com/GiladGlo/Hollowroot.git
git ls-remote --exit-code origin main >nul 2>nul && git pull --no-rebase --no-edit --allow-unrelated-histories -X ours origin main
git push -u origin main
echo.
if errorlevel 1 (echo PUSH FAILED - see messages above) else (echo Pushed to https://github.com/GiladGlo/Hollowroot)
pause
