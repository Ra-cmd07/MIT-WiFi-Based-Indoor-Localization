@echo off
echo ============================================================
echo   Restarting Trilateration Server
echo ============================================================
echo.
echo This will restart the server to apply the student marker
echo click handler fix.
echo.
echo Press any key to continue or Ctrl+C to cancel...
pause > nul
echo.
echo Starting server...
python trilateration_server_MULTI.py
