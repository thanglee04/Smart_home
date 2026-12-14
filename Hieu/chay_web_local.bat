@echo off
chcp 65001 >nul
echo =========================================================
echo Khoi dong Web Bluetooth Dashboard tai http://localhost:8080
echo Mo trinh duyet Google Chrome hoac Microsoft Edge de su dung!
echo =========================================================
cd /d "%~dp0web_dashboard"
start "" "http://localhost:8080"
python -m http.server 8080
pause
