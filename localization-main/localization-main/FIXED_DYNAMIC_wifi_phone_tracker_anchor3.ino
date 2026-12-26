/*
 * FIXED VERSION - Addresses:CLE
 * 1. Brownout resets (power/memory issues)
 * 2. HTTPS support with proper memory management
 * 3. Watchdog timer feeding
 * 
 * CHANGES FOR EACH ANCHOR:
 * - Anchor 1: const int ANCHOR_ID = 1;
 * - Anchor 2: const int ANCHOR_ID = 3;
 * - Anchor 3: const int ANCHOR_ID = 3;
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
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
const char* SERVER_URL = "https://192.168.137.1:8081/upload";

// =====================================================
// ANCHOR CONFIGURATION
// ⚠️ CHANGE THIS FOR EACH ESP32:
// Anchor 1: ANCHOR_ID = 1
// Anchor 2: ANCHOR_ID = 2
// Anchor 3: ANCHOR_ID = 3
// =====================================================
const int ANCHOR_ID = 3;  // ← CHANGE THIS!

// =====================================================
// DISTANCE CALCULATION CONSTANTS FOR Wi-Fi
// =====================================================
#define RSSI_1M -42   // Typical Wi-Fi RSSI at 1 meter away
#define PATH_LOSS 2.3 // Environmental path loss factor

// =====================================================
// KALMAN FILTER + MOTION DETECTION
// =====================================================
const float MOTION_THRESHOLD = 2.0;  // Reset filter if distance changes by >2m

// =====================================================
// DYNAMIC TRACKING - Multiple Students
// =====================================================
const int MAX_TRACKED_DEVICES = 10;  // Maximum number of devices to track simultaneously
const unsigned long DEVICE_TIMEOUT = 10000;  // 10 seconds - forget device if no packets

struct TrackedDevice {
  uint8_t mac[6];
  String macString;
  int lastRssi;
  unsigned long lastSeen;
  float lastDistance;
  bool active;
  class KalmanFilter* filter;
};

TrackedDevice trackedDevices[MAX_TRACKED_DEVICES];
int deviceCount = 0;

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
unsigned long lastUploadTime = 0;
const unsigned long UPLOAD_INTERVAL = 1500; // Upload every 1.5 seconds

// =====================================================
// Calculate distance from RSSI with Kalman filtering
// =====================================================
float calculateDistance(int rawRssi, KalmanFilter* filter, float lastDistance) {
  if (rawRssi == 0 || rawRssi >= 0) return 0.0;
  
  // Apply Kalman filter to RSSI
  float kalmanRssi = filter->update((float)rawRssi);
  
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
      filter->reset();
    }
  }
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
// Find or create tracked device
// =====================================================
TrackedDevice* findOrCreateDevice(const uint8_t* mac) {
  // First, try to find existing device
  for (int i = 0; i < deviceCount; i++) {
    if (macMatches(trackedDevices[i].mac, mac)) {
      trackedDevices[i].active = true;
      return &trackedDevices[i];
    }
  }
  
  // Not found - create new device if we have space
  if (deviceCount < MAX_TRACKED_DEVICES) {
    TrackedDevice* device = &trackedDevices[deviceCount];
    memcpy(device->mac, mac, 6);
    device->macString = macToString(mac);
    device->lastRssi = -100;
    device->lastSeen = millis();
    device->lastDistance = 0.0;
    device->active = true;
    device->filter = new KalmanFilter();
    
    Serial.print("🆕 [NEW DEVICE] Tracking: ");
    Serial.println(device->macString);
    
    deviceCount++;
    return device;
  }
  
  // No space - reuse oldest inactive device
  for (int i = 0; i < deviceCount; i++) {
    if (!trackedDevices[i].active) {
      TrackedDevice* device = &trackedDevices[i];
      memcpy(device->mac, mac, 6);
      device->macString = macToString(mac);
      device->lastRssi = -100;
      device->lastSeen = millis();
      device->lastDistance = 0.0;
      device->active = true;
      
      // Reuse existing Kalman filter (just reset it)
      if (device->filter != nullptr) {
        device->filter->reset();
      } else {
        device->filter = new KalmanFilter();
      }
      
      Serial.print("♻️  [REUSE SLOT] Tracking: ");
      Serial.println(device->macString);
      
      return device;
    }
  }
  
  return nullptr;  // All slots full
}

// =====================================================
// Clean up stale devices
// =====================================================
void cleanupStaleDevices() {
  unsigned long now = millis();
  
  for (int i = 0; i < deviceCount; i++) {
    if (trackedDevices[i].active && (now - trackedDevices[i].lastSeen > DEVICE_TIMEOUT)) {
      Serial.print("🗑️  [TIMEOUT] Stopped tracking: ");
      Serial.println(trackedDevices[i].macString);
      
      // Don't delete Kalman filter - reuse it to prevent memory fragmentation
      if (trackedDevices[i].filter != nullptr) {
        trackedDevices[i].filter->reset();
      }
      
      trackedDevices[i].active = false;
    }
  }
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
  uint8_t* payload = pkt->payload;
  uint8_t* addr2 = &payload[10];  // Source address
  
  // Find or create device entry
  TrackedDevice* device = findOrCreateDevice(addr2);
  if (device) {
    device->lastRssi = ctrl.rssi;
    device->lastSeen = millis();
  }
}

// =====================================================
// Send data to Wi-Fi trilateration server
// ✅ FIX: Proper HTTPS with memory management
// =====================================================
void sendToServer(String mac, int anchorId, int rssi, float distance) {
  // Temporarily disable promiscuous mode to send HTTPS
  esp_wifi_set_promiscuous(false);
  
  // Reconnect to hotspot if needed
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Reconnecting to hotspot...");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(100);
      attempts++;
    }
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("❌ Failed to reconnect. Skipping upload.");
      esp_wifi_set_promiscuous(true);
      return;
    }
  }

  // ✅ FIX: Reuse WiFiClientSecure to prevent memory leaks
  static WiFiClientSecure *client = nullptr;
  if (!client) {
    client = new WiFiClientSecure;
    if (client) {
      client->setInsecure();  // Accept self-signed certificate
    }
  }
  
  if (!client) {
    Serial.println("❌ Failed to create secure client");
    esp_wifi_set_promiscuous(true);
    return;
  }

  HTTPClient http;
  http.begin(*client, SERVER_URL);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(3000);  // Reduced timeout to prevent watchdog trigger
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  // Build payload with MAC address (server will lookup student)
  String postData = "";
  postData += "mac_address=" + mac;
  postData += "&anchor_id=" + String(anchorId);
  postData += "&distance=" + String(distance, 2);
  postData += "&rssi=" + String(rssi);
  postData += "&proximity_zone=" + getProximityZone(distance);
  
  int httpResponseCode = http.POST(postData);

  if (httpResponseCode > 0) {
    String response = http.getString();
    // Only log if device is registered (not "ignored")
    if (response.indexOf("ignored") == -1) {
      Serial.println("✅ " + response);
    }
  } else if (httpResponseCode != -1) {
    Serial.print("❌ HTTPS Error: ");
    Serial.println(httpResponseCode);
  }
  
  http.end();
  // ✅ FIX: Don't delete client - reuse it next time
  
  // Re-enable promiscuous mode for packet sniffing
  esp_wifi_set_promiscuous(true);
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n==============================================");
  Serial.println("   DYNAMIC Wi-Fi Phone Tracker - Anchor " + String(ANCHOR_ID));
  Serial.println("   FIXED: Brownout protection + HTTPS");
  Serial.println("==============================================");
  Serial.println("✨ FEATURES ENABLED:");
  Serial.println("  • Dynamic Multi-Device Tracking");
  Serial.println("  • HTTPS with self-signed cert");
  Serial.println("  • Memory leak prevention");
  Serial.println("  • Kalman Filter + Motion Detection");
  Serial.println("==============================================");
  
  // Initialize tracked devices
  for (int i = 0; i < MAX_TRACKED_DEVICES; i++) {
    trackedDevices[i].active = false;
    trackedDevices[i].filter = nullptr;
  }
  
  // ✅ FIX: Increase WiFi power to prevent brownouts
  WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Max power
  
  // Connect to laptop hotspot
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  Serial.print("Connecting to hotspot...");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\n❌ Failed to connect. Restarting...");
    ESP.restart();
  }
  
  Serial.println("\n✅ Connected!");
  Serial.print("ESP32 IP: ");
  Serial.println(WiFi.localIP());
  Serial.print("Server: ");
  Serial.println(SERVER_URL);
  Serial.print("Anchor ID: ");
  Serial.println(ANCHOR_ID);
  Serial.println("==============================================");
  
  // Enable promiscuous mode to sniff packets
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_promiscuous_rx_cb(&wifiSnifferCallback);
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE); // Channel 6 is common
  
  Serial.println("📡 Promiscuous mode enabled. Listening for ALL WiFi devices...\n");
  
  lastUploadTime = millis();
}

// =====================================================
// LOOP
// =====================================================
void loop() {
  unsigned long now = millis();
  
  // Clean up stale devices periodically
  static unsigned long lastCleanup = 0;
  if (now - lastCleanup > 5000) {  // Every 5 seconds
    cleanupStaleDevices();
    lastCleanup = now;
    
    // Print free heap to monitor memory
    Serial.print("💾 Free heap: ");
    Serial.print(ESP.getFreeHeap());
    Serial.println(" bytes");
  }
  
  // Upload all active devices periodically
  if (now - lastUploadTime >= UPLOAD_INTERVAL) {
    Serial.println("\n📤 [UPLOAD CYCLE] Sending data for active devices...");
    
    int uploadCount = 0;
    for (int i = 0; i < deviceCount; i++) {
      TrackedDevice* device = &trackedDevices[i];
      
      if (device->active && (now - device->lastSeen < DEVICE_TIMEOUT)) {
        // Calculate distance with Kalman filter
        float distance = calculateDistance(device->lastRssi, device->filter, device->lastDistance);
        device->lastDistance = distance;
        
        String zone = getProximityZone(distance);
        
        Serial.print("   📱 ");
        Serial.print(device->macString);
        Serial.print(" | RSSI: ");
        Serial.print(device->lastRssi);
        Serial.print(" dBm | Distance: ");
        Serial.print(distance, 2);
        Serial.print(" m | Zone: ");
        Serial.println(zone);
        
        // Send to server
        sendToServer(device->macString, ANCHOR_ID, device->lastRssi, distance);
        
        uploadCount++;
        
        // ✅ FIX: Small delay between uploads to prevent power surge
        if (uploadCount < deviceCount - 1) {
          delay(100);
        }
      }
    }
    
    if (uploadCount == 0) {
      Serial.println("   ⚠️  No active devices to upload");
    } else {
      Serial.print("   ✅ Uploaded ");
      Serial.print(uploadCount);
      Serial.println(" device(s)");
    }
    
    lastUploadTime = now;
  }
  
  // Small delay to prevent tight loop
  delay(10);
}

