# Fixed Arduino Sketches for Wi-Fi Phone Tracking

## 🔧 What Was Wrong with the Original Sketch?

The original `updatewifiwatch_withServer1.ino` had **two critical problems**:

### Problem 1: MAC Address Mismatch
```cpp
// ❌ WRONG - Byte array doesn't match the string!
const uint8_t TARGET_MAC[6] = { 0x46, 0xB7, 0xD2, 0xB0, 0x77, 0x00 };
const char* TARGET_MAC_STRING = "42:77:0e:94:20:dd"; // Bernie's correct MAC
```

The byte array was **completely different** from Bernie's actual MAC address!

### Problem 2: Wrong Detection Method
```cpp
// ❌ WRONG - This measures signal to the HOTSPOT, not the phone!
int currentRssi = WiFi.RSSI();
```

`WiFi.RSSI()` measures the signal strength **TO** the laptop hotspot that the ESP32 is **connected to**, NOT Bernie's phone. This is why it was detecting the laptop instead of the phone.

---

## ✅ What the Fixed Sketches Do

### Fix 1: Correct MAC Address
```cpp
// ✅ CORRECT - Properly formatted Bernie's phone MAC
const uint8_t TARGET_MAC[6] = {0x42, 0x77, 0x0e, 0x94, 0x20, 0xdd};
const String TARGET_MAC_STRING = "42:77:0e:94:20:dd";
```

### Fix 2: Wi-Fi Promiscuous Mode (Packet Sniffing)
The fixed sketches use **promiscuous mode** to capture ALL Wi-Fi packets in the air, then filter for packets coming FROM or going TO Bernie's phone MAC address.

```cpp
// ✅ CORRECT - Sniff packets in the air and look for Bernie's phone
void wifiSnifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
  // Extract MAC addresses from every packet
  // Check if source OR destination matches Bernie's phone
  if (macMatches(addr2, TARGET_MAC) || macMatches(addr1, TARGET_MAC)) {
    lastRssi = ctrl.rssi;  // Capture the RSSI
    lastPacketTime = millis();
  }
}
```

---

## 📁 Files Created

Three fixed sketches (one for each anchor):

1. **FIXED_wifi_phone_tracker_anchor1.ino** - Upload to ESP32 #1 (Anchor 1)
2. **FIXED_wifi_phone_tracker_anchor2.ino** - Upload to ESP32 #2 (Anchor 2)
3. **FIXED_wifi_phone_tracker_anchor3.ino** - Upload to ESP32 #3 (Anchor 3)

**Only difference between files:** The `ANCHOR_ID` constant (1, 2, or 3)

---

## 🚀 How to Upload

### Step 1: Open Arduino IDE

### Step 2: Upload to Each ESP32
1. Connect ESP32 #1 via USB
2. Open `FIXED_wifi_phone_tracker_anchor1.ino`
3. Select the correct board: **ESP32 Dev Module**
4. Select the correct COM port
5. Click **Upload**
6. Repeat for ESP32 #2 and #3 with their respective sketch files

### Step 3: Check Serial Monitor
After uploading, open Serial Monitor (115200 baud) to see:

```
==============================================
   Wi-Fi Phone Tracker - Anchor 1
   (Promiscuous Mode Packet Sniffer)
==============================================
Connecting to hotspot...
✅ Connected!
ESP32 IP: 192.168.137.X
Server: http://192.168.137.1:8081/upload
Anchor ID: 1
Target ID: 1
Target MAC: 42:77:0e:94:20:dd
==============================================
📡 Promiscuous mode enabled. Listening for Bernie's phone...

📱 DETECTED Bernie's phone! RSSI: -45 dBm | Type: DATA | Src: 42:77:0e:94:20:dd

🎯 Wi-Fi Anchor 1 Tracking:
RSSI: -45 dBm | Distance: 2.34 m | Zone: CLOSE

📡 Uploading to Server...
target_id=1&anchor_id=1&distance=2.34&rssi=-45&proximity_zone=CLOSE
HTTP Response: 200
✅ Data uploaded successfully
```

---

## 🔍 How It Works

### 1. **Dual Mode Operation**

The ESP32 operates in a clever dual mode:

**Mode A: Promiscuous Mode (Packet Sniffing)**
- Captures ALL Wi-Fi packets in the air
- Filters for Bernie's phone MAC address
- Records RSSI (signal strength)

**Mode B: Normal Wi-Fi (Data Upload)**
- Temporarily disables promiscuous mode
- Connects to laptop hotspot
- Uploads data to trilateration server via HTTP POST
- Re-enables promiscuous mode

### 2. **Packet Detection**

The sketch looks for Bernie's phone in TWO scenarios:

**A. Phone is TRANSMITTING (Source Address)**
```cpp
if (macMatches(addr2, TARGET_MAC)) {
  // Phone is sending data (most common)
  lastRssi = ctrl.rssi;
}
```

**B. Phone is RECEIVING (Destination Address)**
```cpp
if (macMatches(addr1, TARGET_MAC)) {
  // Phone is receiving data
  lastRssi = ctrl.rssi;
}
```

### 3. **Distance Calculation**

Same formula as before:
```cpp
distance = 10^((RSSI_1M - RSSI) / (10 * PATH_LOSS))
```

Where:
- `RSSI_1M = -42 dBm` (typical Wi-Fi at 1 meter)
- `PATH_LOSS = 2.3` (environmental factor)

---

## ⚙️ Configuration Options

### Change Wi-Fi Channel (if needed)

If your laptop hotspot uses a different channel:

```cpp
esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE); // Change 6 to your channel
```

Common channels: 1, 6, 11

**How to find your hotspot channel:**
- Windows: `netsh wlan show hostednetwork`
- Or use a Wi-Fi analyzer app

### Adjust Upload Interval

```cpp
const unsigned long UPLOAD_INTERVAL = 1500; // milliseconds (1.5 seconds)
```

Increase for less frequent updates, decrease for more frequent (but more network traffic).

### Adjust Packet Timeout

```cpp
const unsigned long PACKET_TIMEOUT = 5000; // 5 seconds
```

If no packets are detected for this duration, the sketch reports "OUT_OF_RANGE".

---

## 🐛 Troubleshooting

### "No packets from Bernie's phone"

**Causes:**
1. Bernie's phone is not connected to the hotspot "JAYR"
2. Bernie's phone MAC address is wrong
3. Wi-Fi channel mismatch
4. Phone is in airplane mode or Wi-Fi is off

**Solutions:**
1. Confirm Bernie's phone shows "Connected to JAYR"
2. Double-check MAC address in phone settings
3. Try different channels (1, 6, 11)
4. Ensure phone Wi-Fi is ON

### "HTTP Error: -1" or "Failed to reconnect"

**Causes:**
- Trilateration server not running
- Wrong server IP address
- Hotspot connection lost

**Solutions:**
1. Confirm Python server is running: `http://192.168.137.1:8081`
2. Check laptop IP hasn't changed
3. Restart hotspot if needed

### ESP32 keeps rebooting

**Causes:**
- Power supply issue (USB cable too weak)
- Memory overflow

**Solutions:**
1. Use a good quality USB cable
2. Comment out debug Serial.print() statements to reduce memory usage

---

## 📊 Expected Behavior

### When Phone is CLOSE (< 3 meters):
```
📱 DETECTED Bernie's phone! RSSI: -35 dBm
🎯 Distance: 1.52 m | Zone: CLOSE
```

### When Phone is IN RANGE (3-10 meters):
```
📱 DETECTED Bernie's phone! RSSI: -55 dBm
🎯 Distance: 6.78 m | Zone: WITHIN_RANGE
```

### When Phone is FAR (> 10 meters):
```
📱 DETECTED Bernie's phone! RSSI: -75 dBm
🎯 Distance: 15.23 m | Zone: OUT_OF_RANGE
```

### When Phone is NOT DETECTED:
```
⚠️  No packets from Bernie's phone (OUT_OF_RANGE)
```

---

## 🎯 Next Steps After Upload

1. **Upload all 3 sketches** to all 3 ESP32 devices
2. **Place ESP32s** at the 3 anchor positions in the classroom
3. **Power on all 3 ESP32s** (via USB or battery)
4. **Connect Bernie's phone** to the "JAYR" hotspot
5. **Start trilateration server**: The Python server should already be running
6. **Open the web map**: http://192.168.137.1:8081
7. **Test movement**: Have Bernie walk around with the phone
8. **Watch the purple dot** move in real-time on the floor plan!

---

## 🔐 Security Note

**Promiscuous mode** captures all Wi-Fi traffic in the area. This is legal for:
- Educational purposes in a controlled environment
- Your own network/hotspot
- Tracking consenting students with permission

**Do NOT use for:**
- Tracking people without consent
- Public networks you don't own
- Commercial surveillance

---

## 💡 Technical Deep Dive

### Why Promiscuous Mode?

Normal Wi-Fi operation only allows the ESP32 to see:
1. Packets addressed TO the ESP32
2. Broadcast packets
3. Signal strength to the ACCESS POINT it's connected to

**Promiscuous mode** breaks this limitation and allows the ESP32 to see:
1. ALL packets in the air (regardless of destination)
2. Signal strength FROM any device (including Bernie's phone)
3. MAC addresses of all nearby devices

This is essential for trilateration because:
- Bernie's phone doesn't send packets TO the ESP32
- Bernie's phone sends packets TO the laptop hotspot
- But the ESP32 can "overhear" those packets and measure their RSSI

### Packet Structure

Wi-Fi packets have this structure:
```
[Frame Control(2 bytes)] [Duration(2)] [Addr1(6)] [Addr2(6)] [Addr3(6)] [Payload...]
```

Where:
- **Addr1**: Destination MAC (who receives)
- **Addr2**: Source MAC (who sends)
- **Addr3**: BSSID (Access Point MAC)

We check **Addr2** (source) primarily because when Bernie's phone is active, it's constantly sending:
- Data packets (browsing, apps)
- Probe requests (looking for networks)
- Association frames (staying connected)

---

## 📞 Support

If the fixed sketches still don't work:

1. Take a screenshot of the Serial Monitor output
2. Confirm Bernie's phone MAC address: Settings → About Phone → Status → Wi-Fi MAC Address
3. Verify laptop hotspot channel
4. Check all 3 ESP32s are powered on
5. Ensure trilateration server is running

Good luck! 🎉
