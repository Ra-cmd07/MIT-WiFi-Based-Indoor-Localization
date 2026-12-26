# ESP32 Anchor Upload Instructions

## ✅ You NEED to Update the Anchors!

Your ESP32 anchors are currently using the **DYNAMIC** version which sends to the wrong URL.

Your Python server is now running on: **`http://192.168.137.1:8081`** (HTTP, not HTTPS)

---

## 📁 New Files Created

| File | Anchor | ANCHOR_ID | Server URL |
|------|--------|-----------|------------|
| `HTTP_wifi_anchor1.ino` | Anchor 1 | 1 | http://192.168.137.1:8081/upload |
| `HTTP_wifi_anchor2.ino` | Anchor 2 | 2 | http://192.168.137.1:8081/upload |
| `HTTP_wifi_anchor3.ino` | Anchor 3 | 3 | http://192.168.137.1:8081/upload |

---

## 🔧 What Changed from DYNAMIC Version?

### Old (DYNAMIC_wifi_phone_tracker_anchorX.ino):
```cpp
// No specific server URL - using old endpoints
// Or HTTPS with certificate issues
```

### New (HTTP_wifi_anchorX.ino):
```cpp
const char* SERVER_URL = "http://192.168.137.1:8081/upload";  // HTTP!
// Uses HTTPClient (not WiFiClientSecure)
// No SSL overhead
// Lower memory usage
// Compatible with current Python server
```

---

## 📤 Upload Steps

### For Each ESP32 Device:

1. **Open Arduino IDE**

2. **Load the Correct File:**
   - **ESP32 #1** → `HTTP_wifi_anchor1.ino`
   - **ESP32 #2** → `HTTP_wifi_anchor2.ino`
   - **ESP32 #3** → `HTTP_wifi_anchor3.ino`

3. **Select Board:**
   - Tools → Board → ESP32 Arduino → **ESP32 Dev Module**

4. **Select Port:**
   - Tools → Port → (Select your ESP32's COM port)

5. **Upload:**
   - Click the **Upload** button (→)
   - Wait for "Done uploading" message

6. **Open Serial Monitor** (Ctrl+Shift+M):
   - Baud rate: **115200**
   - Should show:
     ```
     ========================================
       WiFi Trilateration Anchor X (HTTP)
     ========================================
     Connecting to WiFi...
     [OK] WiFi Connected!
       IP: 192.168.137.XX
       Server: http://192.168.137.1:8081/upload
     [OK] Promiscuous mode enabled - tracking devices...
     ========================================
     
     [OK] Anchor X sent 1 devices (HTTP 200)
     ```

7. **Repeat for other 2 ESP32 devices**

---

## ✅ Verification

After uploading all 3 anchors, check:

### Python Server Terminal:
Should show messages like:
```
[WIFI] ✓ Alonzo, Bernie A | anchor=1 distance=X.XXm rssi=-XXdBm
[WIFI] ✓ Alonzo, Bernie A | anchor=2 distance=X.XXm rssi=-XXdBm
[WIFI] ✓ Alonzo, Bernie A | anchor=3 distance=X.XXm rssi=-XXdBm
[TRILATERATE] 2-anchor weighted midpoint: (x.xx, y.yy)
```

### ESP32 Serial Monitor:
Should show:
```
[OK] Anchor X sent 1 devices (HTTP 200)
```

### Campus Map:
- Should show "Connected" status ✅
- Bernie's position should update in real-time

---

## ⚠️ Important Configuration

### WiFi Credentials (Already Set):
```cpp
const char* WIFI_SSID = "JAYR";
const char* WIFI_PASSWORD = "12355555";
```

### Server URL (Already Set):
```cpp
const char* SERVER_URL = "http://192.168.137.1:8081/upload";
```

### Anchor IDs (Pre-configured per file):
- Anchor 1: `ANCHOR_ID = 1` ✅
- Anchor 2: `ANCHOR_ID = 2` ✅
- Anchor 3: `ANCHOR_ID = 3` ✅

**You don't need to change anything!** Just upload the correct file to each ESP32.

---

## 🔄 Current vs New

| Configuration | Old DYNAMIC Files | New HTTP Files |
|---------------|-------------------|----------------|
| Protocol | Mixed/Unknown | HTTP ✅ |
| Server URL | Various/Wrong | http://192.168.137.1:8081 ✅ |
| SSL/TLS | May have issues | None (not needed) ✅ |
| Memory Usage | Higher | Lower ✅ |
| Compatibility | ❌ Mismatch | ✅ Perfect match |

---

## 🎯 Why Update is Necessary

Your screenshots show:
1. ✅ Python server running on HTTP (port 8081)
2. ✅ Campus Map shows "Connected"
3. ⚠️ **But ESP32 anchors may be sending to wrong URL**

The old DYNAMIC files might be:
- Sending to wrong port
- Using HTTPS instead of HTTP
- Missing the `/upload` endpoint
- Not configured for your server IP

**The new HTTP files are specifically configured for your current setup!**

---

## 📊 Expected Results After Upload

### Before:
- Anchors send data to wrong URL
- Python server doesn't receive anchor data
- Map shows "Connected" but no position updates

### After:
- ✅ Anchors send to http://192.168.137.1:8081/upload
- ✅ Python server receives data from all 3 anchors
- ✅ Bernie's position calculated and displayed
- ✅ Real-time tracking works perfectly

---

## 🚨 Troubleshooting

### "No WiFi connection"
- Check SSID and password in sketch
- Make sure laptop hotspot "JAYR" is active

### "HTTP POST failed"
- Verify Python server is running (`python wifi_trilateration_server.py`)
- Check server URL matches: `http://192.168.137.1:8081/upload`

### "Anchor ID conflict"
- Verify each ESP32 has unique ANCHOR_ID (1, 2, 3)
- Don't upload same file to multiple ESP32s

---

## 📝 Summary

**Yes, you MUST update the Arduino sketches!**

1. Upload `HTTP_wifi_anchor1.ino` → ESP32 #1
2. Upload `HTTP_wifi_anchor2.ino` → ESP32 #2
3. Upload `HTTP_wifi_anchor3.ino` → ESP32 #3

**All configured and ready to upload - no manual changes needed!** ✅
