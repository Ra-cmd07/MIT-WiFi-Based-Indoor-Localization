#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <math.h>

// =====================================================
// Laptop Hotspot Credentials
// =====================================================
const char* WIFI_SSID = "JAYR";
const char* WIFI_PASSWORD = "12355555";

// =====================================================
// Wi-Fi TRILATERATION SERVER ENDPOINT
// =====================================================
const char* SERVER_URL = "http://192.168.137.1:8081/upload";

// =====================================================
// TARGET DEVICE (Student being tracked) - BERNIE'S PHONE
// MAC: 42:77:0e:94:20:dd
// =====================================================
const uint8_t TARGET_MAC[6] = {0x42, 0x77, 0x0e, 0x94, 0x20, 0xdd};
const String TARGET_MAC_STRING = "42:77:0e:94:20:dd";

// =====================================================
// ANCHOR CONFIGURATION
// Change this for each ESP32:
// Anchor 1: ANCHOR_ID = 1
// Anchor 2: ANCHOR_ID = 2
// Anchor 3: ANCHOR_ID = 3
// =====================================================
const int ANCHOR_ID = 1;
const int TARGET_ID = 1;  // 1=Bernie

// =====================================================
// DISTANCE CALCULATION CONSTANTS FOR Wi-Fi
// =====================================================
#define RSSI_1M -42   // Typical Wi-Fi RSSI at 1 meter away
#define PATH_LOSS 2.3 // Environmental path loss factor

// =====================================================
// ADVANCED FILTERING - Option C Implementation
// =====================================================
const float MOTION_THRESHOLD = 2.0;  // Reset filters if distance changes by >2m

// ==================== ADVANCED FILTER CLASSES ====================

// ── 1. Median Filter (removes signal spikes/outliers) ──────────────
class MedianFilter {
private:
  static const int WINDOW = 7;
  int _buf[WINDOW];
  int _tmp[WINDOW];
  uint8_t _idx   = 0;
  uint8_t _count = 0;
  
public:
  void push(int v) {
    _buf[_idx] = v;
    _idx = (_idx + 1) % WINDOW;
    if (_count < WINDOW) _count++;
  }
  
  bool ready() const { return _count == WINDOW; }
  
  float value() {
    memcpy(_tmp, _buf, _count * sizeof(int));
    for (int i = 0; i < _count - 1; i++) {
      for (int j = 0; j < _count - i - 1; j++) {
        if (_tmp[j] > _tmp[j + 1]) {
          int temp = _tmp[j];
          _tmp[j] = _tmp[j + 1];
          _tmp[j + 1] = temp;
        }
      }
    }
    return (float)_tmp[_count / 2];
  }
  
  void reset() {
    _idx = 0;
    _count = 0;
  }
};

// ── 2. EWMA Filter (exponential weighted moving average) ──────────
class EWMA {
private:
  float _v    = 0.0f;
  bool  _init = false;
  static constexpr float ALPHA = 0.6f;  // ✨ More responsive (Option C)
  
public:
  float update(float x) {
    if (!_init) {
      _v = x;
      _init = true;
    } else {
      _v = ALPHA * x + (1.0f - ALPHA) * _v;
    }
    return _v;
  }
  
  void reset() {
    _init = false;
    _v = 0.0f;
  }
};

// ── 3. Kalman Filter (optimal RSSI estimator) ─────────────────────
class KalmanFilter {
private:
  float _x    = 0.0f;
  float _p    = 1.0f;
  bool  _init = false;
  static constexpr float Q = 0.012f;  // ✨ Faster tracking (Option C)
  static constexpr float R = 0.08f;
  
public:
  float update(float z) {
    if (!_init) {
      _x = z;
      _init = true;
      return _x;
    }
    _p += Q;
    float k = _p / (_p + R);
    _x += k * (z - _x);
    _p *= (1.0f - k);
    return _x;
  }
  
  void reset() {
    _init = false;
    _x = 0.0f;
    _p = 1.0f;
  }
};

// ══════════════════════════════════════════════════════════════════

// =====================================================
// Tracking variables
// =====================================================
int lastRssi = -100;
unsigned long lastPacketTime = 0;
unsigned long lastUploadTime = 0;
const unsigned long UPLOAD_INTERVAL = 1500; // Upload every 1.5 seconds
const unsigned long PACKET_TIMEOUT = 5000;   // Consider device gone after 5 seconds

// Filter instances
MedianFilter medianFilter;
EWMA ewmaFilter;
KalmanFilter kalmanFilter;

// Motion detection
float lastDistance = 0.0;

// =====================================================
// Calculate distance from RSSI with advanced filtering
// =====================================================
float calculateDistance(int rawRssi) {
  if (rawRssi == 0 || rawRssi >= 0) return 0.0;
  
  // Stage 1: Median filter (removes spikes/outliers)
  medianFilter.push(rawRssi);
  
  // Wait for median filter to warm up (7 samples)
  if (!medianFilter.ready()) {
    // During warm-up, use simple calculation
    float distance = pow(10.0, ((float)RSSI_1M - rawRssi) / (10.0 * PATH_LOSS));
    distance = constrain(distance, 0.1, 30.0);
    return distance;
  }
  
  // Stage 2: Get median value
  float medianRssi = medianFilter.value();
  
  // Stage 3: EWMA (smooth trends)
  float ewmaRssi = ewmaFilter.update(medianRssi);
  
  // Stage 4: Kalman (optimal estimation)
  float kalmanRssi = kalmanFilter.update(ewmaRssi);
  
  // Apply RSSI compensation for very close distances (RSSI saturation)
  if (kalmanRssi > -50) {
    kalmanRssi = -50 + (kalmanRssi + 50) * 0.5;  // Dampen very strong signals
  }
  
  // Calculate distance using path loss model
  float distance = pow(10.0, ((float)RSSI_1M - kalmanRssi) / (10.0 * PATH_LOSS));
  
  // Apply distance correction for known Wi-Fi behavior
  if (distance < 0.5) {
    distance = distance * 0.8;  // Correct short-range overestimation
  } else if (distance > 10.0) {
    distance = distance * 1.2;  // Correct long-range underestimation
  }
  
  // Clamp to reasonable range
  distance = constrain(distance, 0.1, 30.0);
  
  // ══════════════════════════════════════════════════════════════════
  // ✨ MOTION DETECTION - Smart Filter Reset (Option C)
  // ══════════════════════════════════════════════════════════════════
  if (lastDistance > 0) {  // Skip first measurement
    float distanceChange = abs(distance - lastDistance);
    
    if (distanceChange > MOTION_THRESHOLD) {
      // Large movement detected! Reset filters for instant response
      Serial.printf("🚶 [MOTION DETECTED] Distance jumped %.2fm → %.2fm (change: %.2fm > %.2fm threshold)\n",
                    lastDistance, distance, distanceChange, MOTION_THRESHOLD);
      Serial.println("   ↳ Resetting filters for instant tracking...");
      
      // Reset EWMA and Kalman filters
      ewmaFilter.reset();
      kalmanFilter.reset();
      // Note: Median filter continues (it's already robust to spikes)
    }
  }
  
  // Remember this distance for next comparison
  lastDistance = distance;
  // ══════════════════════════════════════════════════════════════════
  
  return distance;
}

// =====================================================
// Determine proximity zone based on distance
// =====================================================
String getProximityZone(float distance) {
  if (distance <= 3.0) {
    return "CLOSE";
  } else if (distance <= 10.0) {
    return "WITHIN_RANGE";
  } else {
    return "OUT_OF_RANGE";
  }
}

// =====================================================
// MAC address comparison helper
// =====================================================
bool macMatches(const uint8_t* mac1, const uint8_t* mac2) {
  for (int i = 0; i < 6; i++) {
    if (mac1[i] != mac2[i]) return false;
  }
  return true;
}

// =====================================================
// MAC address to string helper
// =====================================================
String macToString(const uint8_t* mac) {
  char buf[18];
  sprintf(buf, "%02x:%02x:%02x:%02x:%02x:%02x",
          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

// =====================================================
// Wi-Fi Packet Sniffer Callback
// This captures ALL Wi-Fi packets in the air
// =====================================================
void wifiSnifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
  // We only care about management and data frames
  if (type != WIFI_PKT_MGMT && type != WIFI_PKT_DATA) return;

  wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
  wifi_pkt_rx_ctrl_t ctrl = pkt->rx_ctrl;
  
  // Extract MAC addresses from the packet
  // Frame structure: [Frame Control(2)] [Duration(2)] [Addr1(6)] [Addr2(6)] [Addr3(6)] ...
  uint8_t* payload = pkt->payload;
  uint8_t* addr1 = &payload[4];   // Destination address
  uint8_t* addr2 = &payload[10];  // Source address
  uint8_t* addr3 = &payload[16];  // BSSID (AP address)

  // Check if Bernie's phone is the SOURCE (phone is transmitting)
  // This is the most reliable way to detect a phone
  if (macMatches(addr2, TARGET_MAC)) {
    lastRssi = ctrl.rssi;
    lastPacketTime = millis();
    
    // Debug output (comment out after testing to reduce serial spam)
    Serial.print("📱 DETECTED Bernie's phone! RSSI: ");
    Serial.print(lastRssi);
    Serial.print(" dBm | Type: ");
    Serial.print(type == WIFI_PKT_MGMT ? "MGMT" : "DATA");
    Serial.print(" | Src: ");
    Serial.println(macToString(addr2));
  }
  
  // Also check if phone is the DESTINATION (phone is receiving)
  else if (macMatches(addr1, TARGET_MAC)) {
    lastRssi = ctrl.rssi;
    lastPacketTime = millis();
    
    // Debug output
    Serial.print("📱 DETECTED Bernie's phone (RX)! RSSI: ");
    Serial.print(lastRssi);
    Serial.print(" dBm | Dst: ");
    Serial.println(macToString(addr1));
  }
}

// =====================================================
// Send data to Wi-Fi trilateration server
// =====================================================
void sendToServer(int targetId, int anchorId, String mac, int rssi, float distance1) {
  // Temporarily disable promiscuous mode to send HTTP
  esp_wifi_set_promiscuous(false);
  
  // Reconnect to hotspot if needed
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Reconnecting to hotspot...");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      attempts++;
    }
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("❌ Failed to reconnect. Skipping upload.");
      // Re-enable promiscuous mode
      esp_wifi_set_promiscuous(true);
      return;
    }
  }

  HTTPClient http;
  http.begin(SERVER_URL);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(5000);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  // Build payload matching trilateration server format
  String postData = "";
  postData += "target_id=" + String(targetId);
  postData += "&anchor_id=" + String(anchorId);
  postData += "&distance=" + String(distance1, 2);
  postData += "&rssi=" + String(rssi);
  postData += "&proximity_zone=" + getProximityZone(distance1);

  Serial.println("\n📡 Uploading to Server...");
  Serial.println(postData);

  int httpResponseCode = http.POST(postData);
  Serial.print("HTTP Response: ");
  Serial.println(httpResponseCode);

  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.println("✅ " + response);
  } else {
    Serial.print("❌ HTTP Error: ");
    Serial.println(httpResponseCode);
  }
  http.end();
  
  // Re-enable promiscuous mode for packet sniffing
  esp_wifi_set_promiscuous(true);
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(2000);
  
  Serial.println("\n==============================================");
  Serial.println("   Wi-Fi Phone Tracker - Anchor " + String(ANCHOR_ID));
  Serial.println("   OPTION C: Advanced Filtering + Motion Detection");
  Serial.println("==============================================");
  Serial.println("✨ ADVANCED FEATURES ENABLED:");
  Serial.println("  • 3-Stage Filter: Median → EWMA → Kalman");
  Serial.println("  • Motion Detection: Auto-reset on >2m change");
  Serial.println("  • Responsive tracking: α=0.6, Q=0.012");
  Serial.println("==============================================");
  
  // Connect to laptop hotspot
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  Serial.print("Connecting to hotspot...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n✅ Connected!");
  Serial.print("ESP32 IP: ");
  Serial.println(WiFi.localIP());
  Serial.print("Server: ");
  Serial.println(SERVER_URL);
  Serial.print("Anchor ID: ");
  Serial.println(ANCHOR_ID);
  Serial.print("Target ID: ");
  Serial.println(TARGET_ID);
  Serial.print("Target MAC: ");
  Serial.println(TARGET_MAC_STRING);
  Serial.println("==============================================");
  
  // Enable promiscuous mode to sniff packets
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_promiscuous_rx_cb(&wifiSnifferCallback);
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE); // Channel 6 is common, adjust if needed
  
  Serial.println("📡 Promiscuous mode enabled. Listening for Bernie's phone...\n");
  
  lastPacketTime = millis();
  lastUploadTime = millis();
}

// =====================================================
// LOOP
// =====================================================
void loop() {
  unsigned long now = millis();
  
  // Check if we've received packets recently
  if (now - lastPacketTime > PACKET_TIMEOUT) {
    // No packets detected for 5 seconds
    if (now - lastUploadTime >= UPLOAD_INTERVAL) {
      Serial.println("⚠️  No packets from Bernie's phone (OUT_OF_RANGE)");
      
      // Send OUT_OF_RANGE signal to server
      sendToServer(TARGET_ID, ANCHOR_ID, TARGET_MAC_STRING, -100, 0.0);
      lastUploadTime = now;
    }
  } else {
    // We have recent packet data, upload periodically
    if (now - lastUploadTime >= UPLOAD_INTERVAL) {
      float distance = calculateDistance(lastRssi);
      String zone = getProximityZone(distance);
      
      Serial.println("\n🎯 Wi-Fi Anchor " + String(ANCHOR_ID) + " Tracking (Filtered):");
      Serial.print("Raw RSSI: ");
      Serial.print(lastRssi);
      Serial.print(" dBm | Filtered Distance: ");
      Serial.print(distance);
      Serial.print(" m | Zone: ");
      Serial.println(zone);
      
      sendToServer(TARGET_ID, ANCHOR_ID, TARGET_MAC_STRING, lastRssi, distance);
      lastUploadTime = now;
    }
  }
  
  delay(100); // Small delay to prevent tight loop
}

/*
 * ==================== ADVANCED FILTERING NOTES ====================
 * 
 * ✨ WHAT'S NEW IN THIS VERSION:
 * 
 * 1. THREE-STAGE FILTER PIPELINE:
 *    Stage 1: Median Filter (7-sample window)
 *            → Removes signal spikes and outliers
 *    Stage 2: EWMA Filter (α=0.6)
 *            → Smooths trends, more responsive than basic average
 *    Stage 3: Kalman Filter (Q=0.012)
 *            → Optimal RSSI estimation with faster tracking
 * 
 * 2. MOTION DETECTION:
 *    • Monitors distance changes between measurements
 *    • If change > 2 meters → Auto-reset EWMA & Kalman filters
 *    • Prevents lag when student moves suddenly
 *    • Instant tracking response to large movements
 * 
 * 3. BENEFITS:
 *    ✅ More stable distance measurements
 *    ✅ Removes RSSI noise and spikes
 *    ✅ Faster response to movement (no manual reset needed)
 *    ✅ Better trilateration accuracy
 * 
 * ==================== CALIBRATION ====================
 * 
 * If distance seems off:
 * 1. Place phone EXACTLY 1 meter from ESP32
 * 2. Note the "Raw RSSI" value
 * 3. Update: #define RSSI_1M -XX (use that value)
 * 4. Re-upload sketch
 * 
 * ==================== END NOTES ====================
 */
