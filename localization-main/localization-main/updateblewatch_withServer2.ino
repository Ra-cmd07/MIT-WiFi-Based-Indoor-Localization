#include <WiFi.h>
#include <HTTPClient.h>

#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

#include <math.h>

// =====================================================
// Wi-Fi
// =====================================================

const char* WIFI_SSID = "JAYR";
const char* WIFI_PASSWORD = "12355555";

// Alternative Wi-Fi
// const char* WIFI_SSID = "Tawski";
// const char* WIFI_PASSWORD = "11234567";

// =====================================================
// PHP SERVER
// =====================================================

const char* SERVER_URL =
  "http://192.168.137.1/upesp32_distance2.php";

// =====================================================
// TARGET BLE DEVICE
// =====================================================

//#define TARGET_ADDRESS "41:43:02:01:69:25"
#define TARGET_ADDRESS "41:43:02:01:69:25" //smartwatch


// =====================================================
// DISTANCE CALCULATION
// =====================================================

#define RSSI_1M -58
#define PATH_LOSS 2.5

BLEScan* pBLEScan;


// =====================================================
// Calculate distance from RSSI
// =====================================================

float calculateDistance(int rssi) {

  return pow(
    10.0,
    ((float)RSSI_1M - rssi) /
    (10.0 * PATH_LOSS)
  );
}


// =====================================================
// Send data to PHP server
// =====================================================

void sendToServer(
  String mac,
  int rssi,
  float distance2
) {

  if (WiFi.status() != WL_CONNECTED) {

    Serial.println("Wi-Fi not connected.");

    return;
  }

  HTTPClient http;

  http.begin(SERVER_URL);

  http.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  // =================================================
  // POST DATA
  // =================================================

  String postData = "";

  postData += "mac=" + mac;
  postData += "&rssi=" + String(rssi);
  postData += "&distance2=" + String(distance2, 2);

  // =================================================
  // Display
  // =================================================

  Serial.println();
  Serial.println("----------------------------");
  Serial.println("Sending BLE data...");
  Serial.println(postData);
  Serial.println("----------------------------");

  // =================================================
  // POST
  // =================================================

  int httpResponseCode =
    http.POST(postData);

  Serial.print("HTTP Response Code: ");
  Serial.println(httpResponseCode);

  // =================================================
  // Response
  // =================================================

  if (httpResponseCode > 0) {

    String response =
      http.getString();

    Serial.println("Server response:");
    Serial.println(response);

  } else {

    Serial.print("HTTP Error: ");
    Serial.println(httpResponseCode);
  }

  http.end();
}

// =====================================================
// BLE CALLBACK
// =====================================================
class MyAdvertisedDeviceCallbacks
  : public BLEAdvertisedDeviceCallbacks {

  void onResult(BLEAdvertisedDevice device) {

    // =================================================
    // Get BLE information
    // =================================================

    String address =
      device.getAddress().toString().c_str();

    int rssi =
      device.getRSSI();

    float distance2 =
      calculateDistance(rssi);

    // =================================================
    // Get device name
    // =================================================

    String deviceName = "";

    if (device.haveName()) {
      deviceName = device.getName().c_str();
    }

    // =================================================
    // Display detected device
    // =================================================

    Serial.println();
    Serial.println("============================");
    Serial.println("BLE DEVICE DETECTED");
    Serial.println("============================");

    Serial.print("MAC: ");
    Serial.println(address);

    Serial.print("RSSI: ");
    Serial.print(rssi);
    Serial.println(" dBm");

    Serial.print("Distance2: ");
    Serial.print(distance2, 2);
    Serial.println(" meters");

    Serial.print("Name: ");

    if (deviceName.length() > 0) {
      Serial.println(deviceName);
    } else {
      Serial.println("<none>");
    }

    // =================================================
    // Send ALL devices to PHP
    // =================================================

    sendToServer(
      address,
      rssi,
      distance2
    );

    Serial.println("============================");
  }
};
// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  // ===================================================
  // Wi-Fi connection
  // ===================================================

  Serial.println();
  Serial.println("Connecting to Wi-Fi...");

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  while (
    WiFi.status() != WL_CONNECTED
  ) {

    delay(500);

    Serial.print(".");
  }

  Serial.println();

  Serial.println("Wi-Fi connected!");

  Serial.print("ESP32 IP address: ");
  Serial.println(
    WiFi.localIP()
  );

  Serial.print("PHP Server: ");
  Serial.println(
    SERVER_URL
  );

  // ===================================================
  // BLE initialization
  // ===================================================

  Serial.println();
  Serial.println("Starting BLE scanner...");

  BLEDevice::init("");

  pBLEScan =
    BLEDevice::getScan();

  pBLEScan->setAdvertisedDeviceCallbacks(
    new MyAdvertisedDeviceCallbacks()
  );

  pBLEScan->setActiveScan(true);

  pBLEScan->setInterval(100);

  pBLEScan->setWindow(99);

  Serial.println("BLE scanner ready.");
}


// =====================================================
// LOOP
// =====================================================

void loop() {
  Serial.println();
  Serial.println("Scanning BLE...");

  // Start scan (returns a pointer)
  BLEScanResults* results = pBLEScan->start(5, false);

  Serial.print("BLE devices found: ");
  Serial.println(results->getCount());

  bool beaconFound = false;

  // Check each device
  for (int i = 0; i < results->getCount(); i++) {
    BLEAdvertisedDevice device = results->getDevice(i);
    String address = device.getAddress().toString().c_str();

    if (address.equalsIgnoreCase(TARGET_ADDRESS)) {
      beaconFound = true;

      int rssi = device.getRSSI();
      float distance2 = calculateDistance(rssi);

      sendToServer(address, rssi, distance2);
      break; // target found, no need to check others
    }
  }

  // If target beacon not found, send 0 distance
  if (!beaconFound) {
    Serial.println("Target beacon NOT found. Sending 0 distance...");
    sendToServer(TARGET_ADDRESS, 0, 0.0);
  }

  pBLEScan->clearResults();
  delay(1000);
}