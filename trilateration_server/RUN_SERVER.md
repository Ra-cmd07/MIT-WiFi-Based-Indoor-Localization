# How to Run the WiFi Trilateration Server

## Command

```bash
cd c:\Users\Windows 11\Downloads\Capstone7\trilateration_server
python wifi_trilateration_server.py
```

---

## Step-by-Step

### Method 1: PowerShell/Command Prompt

1. Open **PowerShell** or **Command Prompt**
2. Copy and paste these commands:

```powershell
cd "c:\Users\Windows 11\Downloads\Capstone7\trilateration_server"
python wifi_trilateration_server.py
```

3. Server will start and show:
```
[DB] ✅ Loaded 105 students from database
============================================================
  ⚡ DYNAMIC TRACKING ENABLED:
    • Students loaded from database: 105
============================================================
[DB Writer] ✅ Background database writer started
[Broadcaster] ✅ Position broadcaster started
============================================================
  🌐 HTTP Server Starting (HTTPS disabled for Windows)
  Admin portal: http://192.168.137.1:8081
  ESP32 anchors: http://192.168.137.1:8081
============================================================
```

4. Keep the terminal window open - **don't close it!**

---

### Method 2: Double-Click Batch File

1. Navigate to folder:
   ```
   c:\Users\Windows 11\Downloads\Capstone7\trilateration_server\
   ```

2. Double-click: **`START_SERVER.bat`**

3. Server starts automatically in a new window

---

### Method 3: VS Code Terminal

1. Open folder in VS Code:
   ```
   c:\Users\Windows 11\Downloads\Capstone7\trilateration_server
   ```

2. Open Terminal (Ctrl + `)

3. Run:
   ```bash
   python wifi_trilateration_server.py
   ```

---

## Verify Server is Running

### Check Process:
```powershell
Get-Process -Name python
```

Should show Python process with PID.

### Check Port:
```powershell
Get-NetTCPConnection -LocalPort 8081 -State Listen
```

Should show port 8081 listening on 0.0.0.0.

### Test URL:
Open in browser: http://192.168.137.1:8081/map_wifi.html

Should show the WiFi positioning map.

---

## Stop the Server

Press **`Ctrl + C`** in the terminal where the server is running.

Or:

```powershell
# Find Python process
Get-Process -Name python

# Stop it (replace PID with actual process ID)
Stop-Process -Id <PID>
```

---

## Troubleshooting

### "python is not recognized"

**Solution:** Add Python to PATH or use full path:
```bash
C:\Python311\python.exe wifi_trilateration_server.py
```

### "Port 8081 is already in use"

**Solution:** Stop existing server first:
```powershell
$proc = Get-Process -Name python -ErrorAction SilentlyContinue
if ($proc) { Stop-Process -Id $proc.Id -Force }
```

Then start again.

### "No module named 'flask'"

**Solution:** Install dependencies:
```bash
pip install flask flask-sock flask-cors mysql-connector-python requests
```

---

## Background Mode (Keeps Running)

### Windows (PowerShell):
```powershell
Start-Process powershell -ArgumentList "-NoExit", "-Command", "cd 'c:\Users\Windows 11\Downloads\Capstone7\trilateration_server'; python wifi_trilateration_server.py"
```

### This opens a new window that stays running even if you close your current terminal.

---

## Summary

**Simple command:**
```bash
cd c:\Users\Windows 11\Downloads\Capstone7\trilateration_server
python wifi_trilateration_server.py
```

**Or just double-click:** `START_SERVER.bat`

**Keep the terminal open** while you use the system!
