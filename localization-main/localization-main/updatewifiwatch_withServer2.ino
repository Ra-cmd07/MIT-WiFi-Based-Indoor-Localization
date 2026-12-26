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
// TARGET DEVICE (Student being tracked)
// IMPORTANT: Update this with the actual Wi-Fi MAC address
// my phone mac address: 62:dc:83:ac:11:0f
// my laptop mac address: 8c:f8:c5:b1:51:48
// =====================================================
const String TARGET_MAC = "42:77:0e:94:20:dd"; 

// =====================================================
// ANCHOR CONFIGURATION
// This is ESP32 Anchor #2
// =====================================================
const int ANCHOR_ID = 2;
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
void sendToServer(int targetId, int anchorId, String mac, int rssi, float distance) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Network offline. Cannot post data.");
    return;
  }

  HTTPClient http;
  http.begin(SERVER_URL);
  
  // Follow redirects and set a timeout
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(5000); 

  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  // Build payload matching trilateration server format
  String postData = "";
  postData += "target_id=" + String(targetId);
  postData += "&anchor_id=" + String(anchorId);
  postData += "&distance=" + String(distance, 2);
  postData += "&rssi=" + String(rssi);
  postData += "&proximity_zone=" + getProximityZone(distance);

  Serial.println("\n----------------------------");
  Serial.println("Sending Wi-Fi Data (Anchor 2)...");
  Serial.println(postData);
  Serial.println("----------------------------");

  int httpResponseCode = http.POST(postData);
  Serial.print("HTTP Response: ");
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
  Serial.println("   Wi-Fi Trilateration - Anchor 2 (ESP32 #2)");
  Serial.println("==============================================");
  
  // Connect to laptop hotspot
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  Serial.print("Connecting to hotspot...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  
  Serial.println("\nConnected to Wi-Fi!");
  Serial.print("ESP32 IP: "); 
  Serial.println(WiFi.localIP());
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
  // Ensure we are connected to the hotspot
  if (WiFi.status() == WL_CONNECTED) {
    
    // 🟢 THE MAGIC LINE: Directly read the signal strength of the hotspot!
    int currentRssi = WiFi.RSSI(); 
    
    // Calculate distance based on RSSI
    float finalDistance = calculateDistance(currentRssi);
    String proximityZone = getProximityZone(finalDistance);

    Serial.println("\n🎯 Wi-Fi Anchor 2 Tracking:");
    Serial.print("Current RSSI: "); 
    Serial.print(currentRssi); 
    Serial.println(" dBm");
    Serial.print("Calculated Distance: "); 
    Serial.print(finalDistance); 
    Serial.println(" meters");
    Serial.print("Proximity Zone: ");
    Serial.println(proximityZone);

    // Send data to trilateration server
    sendToServer(TARGET_ID, ANCHOR_ID, TARGET_MAC, currentRssi, finalDistance);
    
  } else {
    Serial.println("\nLost connection to hotspot. Reconnecting...");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  delay(1500); // Check and upload values every 1.5 seconds
}
