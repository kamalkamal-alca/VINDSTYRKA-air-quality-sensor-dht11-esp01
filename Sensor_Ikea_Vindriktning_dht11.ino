#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <SoftwareSerial.h>
#include "DHT.h"

// DHT11 Sensor setup
#define DHT_PIN 2  // GPIO2 for DHT11
#define DHT_TYPE DHT11
DHT dht(DHT_PIN, DHT_TYPE);

// Software Serial for PM1006 sensor (RX only)
SoftwareSerial pmSerial(3, 255); // RX on GPIO3, TX not used (255 = no pin)

// WiFi credentials
const char* wifiNetworks[][2] = {{"wifi1", "pass1"},{"wifi2", "pass2"}};
const int numNetworks = 2;

// Global variables for sensor data
float pm025 = 0;
String status = "Initializing";
float temperature = 0;
float humidity = 0;
unsigned long lastUpdate = 0;
unsigned long lastDHTRead = 0;

ESP8266WebServer server(80);

// PM1006 packet validation
bool vindriktningValidPacket(uint8_t data[20]) {
  if (data[0] != 0x16 || data[1] != 0x11 || data[2] != 0x0B) {
    return false;
  }
  
  // Calculate checksum
  uint8_t cs = 0;
  for (int x = 0; x < 19; x++) {
    cs = (cs + data[x]) & 0xFF;
  }
  return ((256 - cs) & 0xFF) == data[19];
}

// PM1006 data decoding
void vindriktningDecode(uint8_t data[20]) {
  float newPm25 = (data[5] << 8 | data[6]) / 10.0;
  String newStatus;
  
  if (newPm25 <= 3.5) {
    newStatus = "Green";
  } else if (newPm25 <= 8.5) {
    newStatus = "Amber";
  } else {
    newStatus = "Red";
  }
  
  // Update global variables
  pm025 = newPm25;
  status = newStatus;
  lastUpdate = millis();
  
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 10000) { // Print every 10 seconds
    Serial.printf("Sensor: PM2.5 = %.1f µg/m³, Status = %s\n", pm025, status.c_str());
    Serial.printf("Temperature: %.1f°C, Humidity: %.1f%%\n", temperature, humidity);
    lastPrint = millis();
  }
}

void readDHT() {
  // Read DHT sensor every 5 seconds (DHT11 is slow)
  if (millis() - lastDHTRead > 5000) {
    float newTemp = dht.readTemperature();
    float newHum = dht.readHumidity();
    
    // Check if any reads failed
    if (!isnan(newTemp)) {
      temperature = newTemp;
    }
    if (!isnan(newHum)) {
      humidity = newHum;
    }
    
    lastDHTRead = millis();
  }
}

void readSensor() {
  static uint8_t data[20];
  static int dataIndex = 0;
  static unsigned long lastByteTime = 0;
  
  while (pmSerial.available()) {
    uint8_t byteRead = pmSerial.read();
    unsigned long currentTime = millis();
    
    // Reset if too much time between bytes (packet timeout)
    if (currentTime - lastByteTime > 100 && dataIndex > 0) {
      dataIndex = 0;
    }
    
    lastByteTime = currentTime;
    
    // Store byte
    if (dataIndex < 20) {
      data[dataIndex++] = byteRead;
    }
    
    // Check if we have a complete packet
    if (dataIndex == 20) {
      if (vindriktningValidPacket(data)) {
        vindriktningDecode(data);
      }
      dataIndex = 0; // Reset for next packet
    }
  }
}

void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  
  Serial.println("Scanning for WiFi networks...");
  int n = WiFi.scanNetworks();
  Serial.println("Scan complete");
  
  if (n == 0) {
    Serial.println("No networks found");
  } else {
    Serial.print(n);
    Serial.println(" networks found:");
    for (int i = 0; i < n; ++i) {
      Serial.print(i + 1);
      Serial.print(": ");
      Serial.print(WiFi.SSID(i));
      Serial.print(" (");
      Serial.print(WiFi.RSSI(i));
      Serial.println(")");
    }
  }
  
  // Try to connect to known networks
  for (int i = 0; i < numNetworks; i++) {
    const char* ssid = wifiNetworks[i][0];
    const char* password = wifiNetworks[i][1];
    
    Serial.printf("Connecting to: %s\n", ssid);
    WiFi.begin(ssid, password);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("\nConnected! IP: %s\n", WiFi.localIP().toString().c_str());
      return;
    }
    
    Serial.println("\nFailed to connect, trying next network...");
    WiFi.disconnect();
    delay(1000);
  }
  
  // If all networks fail, start AP
  Serial.println("Starting Access Point...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP("AirQualitySensor", "12345678");
  Serial.printf("AP Started. IP: %s\n", WiFi.softAPIP().toString().c_str());
}

void handleRoot() {
  String colorClass = status;
  colorClass.toLowerCase();
  unsigned long secondsAgo = (millis() - lastUpdate) / 1000;
  
  String html = "<!DOCTYPE html><html>";
  html += "<head>";
  html += "<title>Air Quality & Environment Monitor</title>";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<meta http-equiv=\"refresh\" content=\"5\">";
  html += "<meta charset=\"UTF-8\">";
  html += "<style>";
  html += "body { font-family: Arial, sans-serif; margin: 20px; background: #f5f5f5; }";
  html += ".container { max-width: 500px; margin: 0 auto; background: white; padding: 20px; border-radius: 10px; box-shadow: 0 2px 10px rgba(0,0,0,0.1); }";
  html += "h1 { color: #333; text-align: center; }";
  html += ".reading { text-align: center; margin: 20px 0; }";
  html += ".value { font-size: 48px; font-weight: bold; margin: 10px 0; }";
  html += ".unit { font-size: 24px; color: #666; }";
  html += ".green { color: #4CAF50; }";
  html += ".amber { color: #FF9800; }";
  html += ".red { color: #F44336; }";
  html += ".status { font-size: 24px; margin: 10px 0; }";
  html += ".dht-reading { display: flex; justify-content: space-around; margin: 20px 0; }";
  html += ".dht-item { text-align: center; }";
  html += ".dht-value { font-size: 24px; font-weight: bold; color: #2196F3; }";
  html += ".dht-label { font-size: 14px; color: #666; margin-top: 5px; }";
  html += ".info { text-align: center; color: #666; margin-top: 30px; }";
  html += "a { color: #2196F3; text-decoration: none; }";
  html += "</style>";
  html += "</head>";
  html += "<body>";
  html += "<div class=\"container\">";
  html += "<h1>Environment Monitor</h1>";
  
  // Air Quality Section
  html += "<div class=\"reading\">";
  html += "<h2>Air Quality</h2>";
  html += "<div class=\"value " + colorClass + "\">" + String(pm025, 1) + " <span class=\"unit\">µg/m³</span></div>";
  html += "<div class=\"status " + colorClass + "\">" + status + " Quality</div>";
  html += "</div>";
  
  // Temperature & Humidity Section
  html += "<div class=\"dht-reading\">";
  html += "<div class=\"dht-item\">";
  html += "<div class=\"dht-value\">" + String(temperature, 1) + "°C</div>";
  html += "<div class=\"dht-label\">Temperature</div>";
  html += "</div>";
  html += "<div class=\"dht-item\">";
  html += "<div class=\"dht-value\">" + String(humidity, 1) + "%</div>";
  html += "<div class=\"dht-label\">Humidity</div>";
  html += "</div>";
  html += "</div>";
  
  // Info Section
  html += "<div class=\"info\">";
  html += "<p><a href=\"/reading\">View JSON Data</a></p>";
  html += "<p>Sensors: PM1006 (Ikea Vindriktning) & DHT11</p>";
  html += "<p>Last update: " + String(secondsAgo) + "s ago</p>";
  html += "</div>";
  
  html += "</div>";
  html += "</body>";
  html += "</html>";
  
  server.send(200, "text/html", html);
}

void handleReading() {
  String json = "{";
  json += "\"pm025\": " + String(pm025, 1) + ",";
  json += "\"status\": \"" + status + "\",";
  json += "\"temperature\": " + String(temperature, 1) + ",";
  json += "\"humidity\": " + String(humidity, 1);
  json += "}";
  server.send(200, "application/json", json);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

void setup() {
  Serial.begin(115200);
  
  // Initialize DHT sensor
  dht.begin();
  
  // Initialize PM1006 sensor serial (9600 baud)
  pmSerial.begin(9600);
  
  Serial.println("\n=== ESP8266 Environment Monitor ===");
  Serial.println("Sensors: PM1006 + DHT11");
  
  connectToWiFi();
  
  // Setup web server routes
  server.on("/", handleRoot);
  server.on("/reading", handleReading);
  server.on("/data", handleReading);
  server.onNotFound(handleNotFound);
  
  server.begin();
  Serial.println("Web server started!");
  
  // Initial delay for sensors to stabilize
  delay(2000);
}

void loop() {
  server.handleClient();
  readSensor();
  readDHT();
  
  // Small delay to prevent busy waiting
  delay(10);
}
