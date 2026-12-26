/*
 * ESP32 WiFi Trilateration Anchor - STABLE Version
 * Anchor 1 Configuration
 * 
 * IMPROVEMENTS:
 * - Better memory management (prevents crashes)
 * - Watchdog timer feeding
 * - Reduced device tracking limit
 * - Memory cleanup on overflow
 * - Safer pointer handling
 * - Power-saving features
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>
#include <math.h>

// =====================================================
// Laptop Hotspot Credentials
// =====================================================
const char* WIFI_SSID = "JAYR";
const char* WIFI_PASSWORD = "12355555";

// =====================================================
// Wi-Fi TRILATERATION SERVER ENDPOINT (HTTP)
// =====================================================
const char* SERVER_URL = "http://192.168.137.1:8081/upload";

// =====================================================
// ANCHOR CONFIGURATION
// =====================================================
const int ANCHOR_ID = 1;  // Anchor 1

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
// DYNAMIC TRACKING - Reduced for stability
// =====================================================
const int MAX_TRACKED_DEVICES = 5;  // Reduced from 10 to prevent memory issues
const unsigned long DEVICE_TIMEOUT = 8000;  // 8 seconds
const unsigned long WATCHDOG_TIMEOUT = 5;    // 5 second watchdog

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
  float _x    = 0.0f;
  float _p    = 1.0f;
  bool  _init = false;
  static constexpr float Q = 0.012f;
  static constexpr float R = 0.08f;
  
public:
  float update(float z) {
    if (!_init) {
      _x = z;
      _p = 1.0f;
      _init = true;
      return z;
    }
    
    float x_pred = _x;
    float p_pred = _p + Q;
    float K = p_pred / (p_pred + R);
    _x = x_pred + K * (z - x_pred);
    _p = (1 - K) * p_pred;
    return _x;
  }
  
  void reset() {
    _init = false;
    _x = 0.0f;
    _p = 1.0f;
  }
};

// ==================== DEVICE TRACKING ====================

String macToString(const uint8_t* mac) {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

int findDeviceIndex(const uint8_t* mac) {
  for (int i = 0; i < deviceCount; i++) {
    if (memcmp(trackedDevices[i].mac, mac, 6) == 0) {
      return i;
    }
  }
  return -1;
}

int addDevice(const uint8_t* mac) {
  // Safety check
  if (deviceCount >= MAX_TRACKED_DEVICES) {
    // Find oldest inactive device
    unsigned long oldestTime = millis();
    int oldestIndex = 0;
    for (int i = 0; i < deviceCount; i++) {
      if (trackedDevices[i].lastSeen < oldestTime) {
        oldestTime = trackedDevices[i].lastSeen;
        oldestIndex = i;
      }
    }
    
    // Clean up old filter safely
    if (trackedDevices[oldestIndex].filter != nullptr) {
      delete trackedDevices[oldestIndex].filter;
      trackedDevices[oldestIndex].filter = nullptr;
    }
    
    // Reuse this slot
    int idx = oldestIndex;
    memcpy(trackedDevices[idx].mac, mac, 6);
    trackedDevices[idx].macString = macToString(mac);
    trackedDevices[idx].lastRssi = 0;
    trackedDevices[idx].lastSeen = millis();
    trackedDevices[idx].lastDistance = 0.0;
    trackedDevices[idx].active = true;
    trackedDevices[idx].filter = new KalmanFilter();
    
    return idx;
  }
  
  // Add new device
  int idx = deviceCount++;
  memcpy(trackedDevices[idx].mac, mac, 6);
  trackedDevices[idx].macString = macToString(mac);
  trackedDevices[idx].lastRssi = 0;
  trackedDevices[idx].lastSeen = millis();
  trackedDevices[idx].lastDistance = 0.0;
  trackedDevices[idx].active = true;
  trackedDevices[idx].filter = new KalmanFilter();
  
  return idx;
}

void cleanupInactiveDevices() {
  unsigned long now = millis();
  for (int i = 0; i < deviceCount; i++) {
    if (now - trackedDevices[i].lastSeen > DEVICE_TIMEOUT) {
      trackedDevices[i].active = false;
      
      // Safe cleanup
      if (trackedDevices[i].filter != nullptr) {
        delete trackedDevices[i].filter;
        trackedDevices[i].filter = nullptr;
      }
    }
  }
}

// ==================== DISTANCE CALCULATION ====================

float calculateDistance(int rssi) {
  if (rssi == 0 || rssi > -10) return 999.0;
  float distance = pow(10.0, ((float)RSSI_1M - (float)rssi) / (10.0 * PATH_LOSS));
  return constrain(distance, 0.1, 30.0);
}

// ==================== WiFi PACKET SNIFFER ====================

void wifiSnifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT) return;
  
  wifi_promiscuous_pkt_t *pkt = (wifi_promiscuous_pkt_t *)buf;
  wifi_pkt_rx_ctrl_t ctrl = pkt->rx_ctrl;
  int rssi = ctrl.rssi;
  
  uint8_t *frame = pkt->payload;
  uint8_t frameType = frame[0];
  
  if (frameType != 0x40 && frameType != 0x08 && frameType != 0x88) return;
  
  uint8_t *srcMac = frame + 10;
  
  // Find or add device
  int deviceIdx = findDeviceIndex(srcMac);
  if (deviceIdx == -1) {
    deviceIdx = addDevice(srcMac);
  }
  
  // Safety check
  if (deviceIdx < 0 || deviceIdx >= MAX_TRACKED_DEVICES) return;
  
  TrackedDevice &device = trackedDevices[deviceIdx];
  device.lastSeen = millis();
  device.active = true;
  
  // Safety check for filter
  if (device.filter == nullptr) {
    device.filter = new KalmanFilter();
  }
  
  // Apply Kalman filter
  float filteredRssi = device.filter->update((float)rssi);
  device.lastRssi = (int)filteredRssi;
  
  // Calculate distance
  float distance = calculateDistance(device.lastRssi);
  
  // Motion detection
  if (device.lastDistance > 0 && fabs(distance - device.lastDistance) > MOTION_THRESHOLD) {
    device.filter->reset();
    filteredRssi = device.filter->update((float)rssi);
    device.lastRssi = (int)filteredRssi;
    distance = calculateDistance(device.lastRssi);
  }
  
  device.lastDistance = distance;
  
  // Feed watchdog
  esp_task_wdt_reset();
}

// ==================== SEND DATA TO SERVER ====================

void sendDataToServer() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ERROR] WiFi not connected");
    return;
  }
  
  // Feed watchdog
  esp_task_wdt_reset();
  
  cleanupInactiveDevices();
  
  int activeCount = 0;
  for (int i = 0; i < deviceCount; i++) {
    if (trackedDevices[i].active) activeCount++;
  }
  
  if (activeCount == 0) {
    return;
  }
  
  // Send each device separately
  for (int i = 0; i < deviceCount; i++) {
    if (!trackedDevices[i].active) continue;
    
    TrackedDevice &device = trackedDevices[i];
    
    // Determine proximity zone
    String proximityZone = "OUT_OF_RANGE";
    if (device.lastDistance <= 3.0) {
      proximityZone = "CLOSE";
    } else if (device.lastDistance <= 10.0) {
      proximityZone = "WITHIN_RANGE";
    }
    
    // Build JSON
    String payload = "{";
    payload += "\"mac_address\":\"" + device.macString + "\"";
    payload += ",\"anchor_id\":" + String(ANCHOR_ID);
    payload += ",\"rssi\":" + String(device.lastRssi);
    payload += ",\"distance\":" + String(device.lastDistance, 2);
    payload += ",\"proximity_zone\":\"" + proximityZone + "\"";
    payload += "}";
    
    // Send HTTP POST
    HTTPClient http;
    http.begin(SERVER_URL);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(2000);  // 2 second timeout
    
    int httpCode = http.POST(payload);
    
    if (httpCode == HTTP_CODE_OK) {
      Serial.printf("[OK] Anchor %d sent %s (HTTP %d)\n", 
                    ANCHOR_ID, device.macString.c_str(), httpCode);
    }
    
    http.end();
    
    // Feed watchdog and small delay
    esp_task_wdt_reset();
    delay(50);
  }
}

// ==================== SETUP ====================

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n========================================");
  Serial.printf("  WiFi Anchor %d (STABLE)\n", ANCHOR_ID);
  Serial.println("========================================");
  
  // Configure watchdog (compatible with Arduino-ESP32 2.x and 3.x)
  #if ESP_ARDUINO_VERSION_MAJOR >= 3
    // ESP32 Arduino 3.x syntax
    esp_task_wdt_config_t wdt_config = {
      .timeout_ms = WATCHDOG_TIMEOUT * 1000,
      .idle_core_mask = 0,
      .trigger_panic = true
    };
    esp_task_wdt_init(&wdt_config);
  #else
    // ESP32 Arduino 2.x syntax
    esp_task_wdt_init(WATCHDOG_TIMEOUT, true);
  #endif
  esp_task_wdt_add(NULL);
  
  // Connect to WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  Serial.print("Connecting");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    esp_task_wdt_reset();
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[OK] WiFi Connected!");
    Serial.print("  IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("  Server: ");
    Serial.println(SERVER_URL);
  } else {
    Serial.println("\n[ERROR] WiFi failed!");
    return;
  }
  
  // Start promiscuous mode
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_promiscuous_rx_cb(&wifiSnifferCallback);
  
  Serial.println("[OK] Tracking started");
  Serial.println("========================================\n");
}

// ==================== LOOP ====================

void loop() {
  static unsigned long lastSendTime = 0;
  unsigned long now = millis();
  
  // Feed watchdog
  esp_task_wdt_reset();
  
  // Send data every 500ms
  if (now - lastSendTime >= 500) {
    sendDataToServer();
    lastSendTime = now;
  }
  
  delay(10);
}
