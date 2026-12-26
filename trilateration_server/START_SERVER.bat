@echo off
echo ============================================================
echo Starting WiFi Trilateration Server
echo ============================================================
echo.
cd /d "%~dp0"
python wifi_trilateration_server.py
pause
