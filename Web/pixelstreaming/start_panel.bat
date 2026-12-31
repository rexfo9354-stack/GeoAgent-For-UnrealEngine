@echo off
cd /d "%~dp0"
echo Building...
call npm run build
echo Starting server...
start "" "D:\ProgramData\anaconda3\python.exe" serve_dist.py 5500
timeout /t 2 >nul
start "" http://127.0.0.1:5500/
echo Opened http://127.0.0.1:5500/
pause
