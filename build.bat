@echo off
chcp 65001 >nul
set "MSYSTEM=MSYS"
"F:\devkitPro\usr\bin\bash.exe" -lc "cd /f/ai/game_dev && make 2>&1"
echo.
echo ==========================================
echo  产物: F:\ai\game_dev\game_dev.nro
echo  拷贝到 SD 卡: sd:/switch/game_dev.nro
echo ==========================================
pause
