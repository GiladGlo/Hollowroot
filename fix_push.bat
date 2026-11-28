@echo off
rem One-time fix: the last two local commits included the raw model zips (base.zip 129 MB, outfits.zip 294 MB),
rem which GitHub rejects (100 MB per-file limit). This rebuilds them as one commit without the big files, then pushes.
cd /d "%~dp0"
git reset --soft d8a90c997fe2c3288ce60a576924e086880bf099 || goto fail
git rm -r -q --cached --ignore-unmatch "art/models/base.zip" "art/models/outfits.zip" "art/models/anims.zip" "art/models/AL_Standard.fbx" "art/models/src" "assets/hero/T_Ranger_Normal.png" "assets/hero/T_Ranger_ORM.png"
git add -A || goto fail
git commit -q -F tools\commit_msg.txt || goto fail
git push -u origin main || goto fail
echo.
echo Pushed to https://github.com/GiladGlo/Hollowroot
pause
exit /b 0
:fail
echo.
echo PUSH FAILED - see messages above
pause
exit /b 1
