#include <WiFi.h>
#include <HTTPClient.h>
#include <math.h>

// =====================================================
// Laptop Hotspot Credentials
// =====================================================
const char* WIFI_SSID = "JAYR";
const char* WIFI_PASSWORD = "12355555";

// =====================================================
// Wi-Fi TRILATERATION SERVER ENDPOINT
// IMPORTANT: Update this IP address to your laptop's IP running the server
// =====================================================
const char* SERVER_URL = "http://192.168.137.1:8081/upload";

// =====================================================
// LAPTOP MAC ADDRESS (For logging purposes)
// my cphone mac address: 62:dc:83:ac:11:0f
// my laptop mac address: 8c:f8:c5:b1:51:48
// =====================================================
const String TARGET_MAC = "42:77:0e:94:20:dd"; 

// =====================================================
// ANCHOR CONFIGURATION
// This is ESP32 Anchor #3
// =====================================================
const int ANCHOR_ID = 3;
const int TARGET_ID = 1;  // 1=Bernie, 2=Kurtt, 3=Rae

// =====================================================
// DISTANCE CALCULATION CONSTANTS FOR Wi-Fi
// =====================================================
#define RSSI_1M -42   // Typical Wi-Fi RSSI at 1 meter away
#define PATH_LOSS 2.3 // Environmental path loss factor

// =====================================================
// Calculate distance from RSSI
// =====================================================
float calculateDistance(int rssi) {
  if (rssi == 0 || rssi == -100) return 0.0;
  return pow(10.0, ((float)RSSI_1M - rssi) / (10.0 * PATH_LOSS));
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
// Send data to Wi-Fi trilateration server
// =====================================================
void sendToServer(int targetId, int anchorId, String mac, int rssi, float distance3) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Network interface offline. Cannot post data.");
    return;
  }

  HTTPClient http;
  http.begin(SERVER_URL);
  
  // Follow redirects and set a strict timeout
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(5000); 

  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  // Build payload matching trilateration server format
  String postData = "";
  postData += "target_id=" + String(targetId);
  postData += "&anchor_id=" + String(anchorId);
  postData += "&distance=" + String(distance3, 2);
  postData += "&rssi=" + String(rssi);
  postData += "&proximity_zone=" + getProximityZone(distance3);

  Serial.println("\n----------------------------");
  Serial.println("Sending Wi-Fi Data (Anchor 3)...");
  Serial.println(postData);
  Serial.println("----------------------------");

  int httpResponseCode = http.POST(postData);
  Serial.print("HTTP Response Code: ");
  Serial.println(httpResponseCode);

  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.println("Server response: " + response);
  } else {
    Serial.print("HTTP Error: ");
    Serial.println(httpResponseCode);
  }
  http.end();
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(2000); 
  Serial.println("\n==============================================");
  Serial.println("   Wi-Fi Trilateration - Anchor 3 (ESP32 #3)");
  Serial.println("==============================================");
  
  // Connect cleanly to your laptop's hotspot
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  Serial.print("Connecting to Laptop Hotspot...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nSuccessfully Connected to Hotspot!");
  Serial.print("ESP32 IP: "); Serial.println(WiFi.localIP());
  Serial.print("Trilateration Server: ");
  Serial.println(SERVER_URL);
  Serial.print("Anchor ID: ");
  Serial.println(ANCHOR_ID);
  Serial.print("Target ID: ");
  Serial.println(TARGET_ID);
  Serial.print("Target MAC: ");
  Serial.println(TARGET_MAC);
  Serial.println("==============================================");
}

// =====================================================
// LOOP (Continuous Real-time Link Tracking)
// =====================================================
void loop() {
  // Ensure we are securely linked to the hotspot
  if (WiFi.status() == WL_CONNECTED) {
    
    // 🟢 THE MAGIC LINE: Directly read the signal strength of your laptop's hotspot!
    int currentRssi = WiFi.RSSI(); 
    
    // Calculate precise floating-point meters based on the connection signal
    float finalDistance = calculateDistance(currentRssi);
    String proximityZone = getProximityZone(finalDistance);

    Serial.println("\n🎯 Wi-Fi Anchor 3 Tracking:");
    Serial.print("Current Signal Strength (RSSI): "); Serial.print(currentRssi); Serial.println(" dBm");
    Serial.print("Calculated Physical Distance:  "); Serial.print(finalDistance); Serial.println(" meters");
    Serial.print("Proximity Zone: ");
    Serial.println(proximityZone);

    // Immediately push data to the trilateration server
    sendToServer(TARGET_ID, ANCHOR_ID, TARGET_MAC, currentRssi, finalDistance);
    
  } else {
    Serial.println("\nLost connection to laptop hotspot. Attempting reconnect...");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  delay(1500); // Check and upload live values every 1.5 seconds smoothly
}
