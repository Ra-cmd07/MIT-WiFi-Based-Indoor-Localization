@echo off
echo ============================================================
echo   Wi-Fi Trilateration Server - Quick Start
echo ============================================================
echo.
echo Starting server on port 8081...
echo.
echo IMPORTANT: Make sure you have:
echo   1. Laptop hotspot "JAYR" enabled
echo   2. 3 ESP32 devices uploaded with firmware
echo   3. Student phone connected to hotspot
echo   4. Backend running on port 5000
echo.
echo Press Ctrl+C to stop server
echo ============================================================
echo.

python wifi_trilateration_server.py

pause
