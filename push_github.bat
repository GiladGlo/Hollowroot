@echo off
setlocal
cd /d "%~dp0"
where git >nul 2>nul || (
    echo Git is not installed.
    goto :fail
)
set "BRANCH="
for /f "delims=" %%i in ('git branch --show-current') do set "BRANCH=%%i"
if not "%BRANCH%"=="main" (
    echo Switch to main before running this script.
    goto :fail
)
git fetch origin main || goto :fail
git merge-base --is-ancestor FETCH_HEAD HEAD || (
    echo GitHub has commits that are missing locally. Integrate them before pushing.
    goto :fail
)
git diff --cached --quiet
if errorlevel 2 goto :fail
if errorlevel 1 (
    git commit -F tools\commit_msg.txt || goto :fail
)
git push -u origin main || goto :fail
echo Push to origin/main completed.
if /i not "%~1"=="nopause" pause
exit /b 0
:fail
echo GitHub update stopped. See the message above.
if /i not "%~1"=="nopause" pause
exit /b 1
