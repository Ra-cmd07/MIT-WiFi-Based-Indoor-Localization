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
// KALMAN FILTER + MOTION DETECTION
// =====================================================
const float MOTION_THRESHOLD = 2.0;  // Reset filter if distance changes by >2m

// ==================== KALMAN FILTER CLASS ====================

class KalmanFilter {
private:
  float _x    = 0.0f;  // Estimated state (filtered RSSI)
  float _p    = 1.0f;  // Estimation error covariance
  bool  _init = false; // Initialization flag
  static constexpr float Q = 0.012f;  // Process noise (faster tracking)
  static constexpr float R = 0.08f;   // Measurement noise
  
public:
  float update(float z) {
    if (!_init) {
      // First measurement - initialize with raw value
      _x = z;
      _init = true;
      return _x;
    }
    
    // Prediction step
    _p += Q;
    
    // Update step
    float k = _p / (_p + R);  // Kalman gain
    _x += k * (z - _x);       // Update estimate
    _p *= (1.0f - k);         // Update error covariance
    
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

// Kalman filter instance
KalmanFilter kalmanFilter;

// Motion detection
float lastDistance = 0.0;

// =====================================================
// Calculate distance from RSSI with Kalman filtering
// =====================================================
float calculateDistance(int rawRssi) {
  if (rawRssi == 0 || rawRssi >= 0) return 0.0;
  
  // Apply Kalman filter to RSSI
  float kalmanRssi = kalmanFilter.update((float)rawRssi);
  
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
  // ✨ MOTION DETECTION - Smart Filter Reset
  // ══════════════════════════════════════════════════════════════════
  if (lastDistance > 0) {  // Skip first measurement
    float distanceChange = abs(distance - lastDistance);
    
    if (distanceChange > MOTION_THRESHOLD) {
      // Large movement detected! Reset Kalman filter for instant response
      Serial.printf("🚶 [MOTION DETECTED] Distance jumped %.2fm → %.2fm (change: %.2fm > %.2fm threshold)\n",
                    lastDistance, distance, distanceChange, MOTION_THRESHOLD);
      Serial.println("   ↳ Resetting Kalman filter for instant tracking...");
      
      kalmanFilter.reset();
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
  Serial.println("   Kalman Filter + Motion Detection");
  Serial.println("==============================================");
  Serial.println("✨ FEATURES ENABLED:");
  Serial.println("  • Kalman Filter: Optimal RSSI estimation (Q=0.012)");
  Serial.println("  • Motion Detection: Auto-reset on >2m change");
  Serial.println("  • Simple & Fast: Direct RSSI → Kalman → Distance");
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
      
      Serial.println("\n🎯 Wi-Fi Anchor " + String(ANCHOR_ID) + " Tracking (Kalman):");
      Serial.print("Raw RSSI: ");
      Serial.print(lastRssi);
      Serial.print(" dBm | Kalman Distance: ");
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
 * ==================== KALMAN FILTER NOTES ====================
 * 
 * ✨ WHAT THIS VERSION HAS:
 * 
 * 1. KALMAN FILTER ONLY:
 *    • Optimal RSSI estimation using Kalman algorithm
 *    • No Median or EWMA filters - simpler & faster
 *    • Parameters: Q=0.012 (fast tracking), R=0.08 (measurement noise)
 * 
 * 2. MOTION DETECTION:
 *    • Monitors distance changes between measurements
 *    • If change > 2 meters → Auto-reset Kalman filter
 *    • Instant tracking response to large movements
 * 
 * 3. BENEFITS:
 *    ✅ Simpler code (only 1 filter class)
 *    ✅ Faster processing (no multi-stage pipeline)
 *    ✅ Still gets motion detection benefits
 *    ✅ Kalman provides optimal estimation
 * 
 * ==================== KALMAN PARAMETERS ====================
 * 
 * Q (Process Noise) = 0.012
 *    • Controls how fast the filter adapts to changes
 *    • Higher Q = faster tracking, less smoothing
 *    • Lower Q = slower tracking, more smoothing
 * 
 * R (Measurement Noise) = 0.08
 *    • Controls how much we trust the RSSI readings
 *    • Higher R = trust less, smoother output
 *    • Lower R = trust more, faster response
 * 
 * ==================== TUNING GUIDE ====================
 * 
 * If distance is too jumpy:
 *    → Lower Q to 0.008 (slower, smoother)
 * 
 * If distance is too slow to respond:
 *    → Raise Q to 0.02 (faster, less smooth)
 * 
 * If RSSI noise causes issues:
 *    → Raise R to 0.12 (trust RSSI less)
 * 
 * ==================== END NOTES ====================
 */
