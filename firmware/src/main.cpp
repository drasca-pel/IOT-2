#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// INCOG IoT local prototype firmware for classic ESP32 DevKit.
// TFT wiring: VCC=3V3, GND=GND, SCK=18, MOSI=23, CS=13, DC=27, RST=26.
// Backlight: 3V3 only if supported by your display board.
// GPIO outputs are logic-level only; do not connect household mains.

static const char* AP_SSID = "INCOG-SETUP";
static const char* AP_PASSWORD = "incogsetup"; // Change before sharing the device.
static const char* API_TOKEN = "incog-local-01"; // Change to a private token.
static const uint8_t OUTPUT_PINS[4] = {25, 32, 33, 16};
static bool outputState[4] = {false, false, false, false};

WebServer server(80);
static const int TFT_CS = 13, TFT_DC = 27, TFT_RST = 26;
Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);

void sendCors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type, X-INCOG-Token");
  server.sendHeader("Access-Control-Allow-Private-Network", "true");
  server.sendHeader("Cache-Control", "no-store");
}
bool authorized() {
  if (server.header("X-INCOG-Token") != String(API_TOKEN)) {
    sendCors();
    server.send(401, "application/json", "{\"ok\":false,\"error\":\"unauthorized\"}");
    return false;
  }
  return true;
}
void sendJson(int code, const String& body) {
  sendCors();
  server.send(code, "application/json", body);
}
void drawMessage(const String& message) {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(1);
  tft.setCursor(4, 5);
  tft.println("INCOG NODE");
  tft.drawFastHLine(4, 17, 150, 0x7BEF);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 28);
  // Print a bounded message; GFX wraps text to the display width.
  tft.setTextWrap(true);
  tft.println(message.substring(0, 160));
  tft.setTextColor(ST77XX_GREEN);
  tft.setCursor(4, 116);
  tft.print("LOCAL CONTROL");
}
void handleStatus() {
  if (!authorized()) return;
  JsonDocument doc;
  doc["ok"] = true;
  doc["device"] = "INCOG-ESP32";
  doc["firmware"] = "1.0.0";
  doc["ip"] = WiFi.softAPIP().toString();
  JsonArray arr = doc["outputs"].to<JsonArray>();
  for (int i = 0; i < 4; i++) {
    JsonObject item = arr.add<JsonObject>();
    item["channel"] = i + 1;
    item["gpio"] = OUTPUT_PINS[i];
    item["on"] = outputState[i];
  }
  String out;
  serializeJson(doc, out);
  sendJson(200, out);
}
void handleOutput() {
  if (!authorized()) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["channel"].is<int>() || !doc["on"].is<bool>()) {
    sendJson(400, "{\"ok\":false,\"error\":\"expected channel and on\"}");
    return;
  }
  int channel = doc["channel"].as<int>();
  if (channel < 1 || channel > 4) {
    sendJson(400, "{\"ok\":false,\"error\":\"channel must be 1..4\"}");
    return;
  }
  bool state = doc["on"].as<bool>();
  int index = channel - 1;
  outputState[index] = state;
  digitalWrite(OUTPUT_PINS[index], state ? HIGH : LOW);
  JsonDocument reply;
  reply["ok"] = true;
  reply["channel"] = channel;
  reply["on"] = state;
  String out;
  serializeJson(reply, out);
  sendJson(200, out);
}
void handleDisplay() {
  if (!authorized()) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["text"].is<const char*>()) {
    sendJson(400, "{\"ok\":false,\"error\":\"expected text\"}");
    return;
  }
  String message = doc["text"].as<String>();
  if (message.length() > 160) message = message.substring(0, 160);
  drawMessage(message);
  sendJson(200, "{\"ok\":true,\"displayed\":true}");
}
void handleOptions() {
  sendCors();
  server.send(204);
}
void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 4; i++) {
    pinMode(OUTPUT_PINS[i], OUTPUT);
    digitalWrite(OUTPUT_PINS[i], LOW);
  }
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3); // Landscape, logical 160 x 128.
  drawMessage("INCOG READY\\nConnect to INCOG-SETUP");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.print("INCOG AP IP: ");
  Serial.println(WiFi.softAPIP());

  const char* headers[] = {"X-INCOG-Token"};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, []() {
    sendCors();
    server.send(200, "text/plain", "INCOG IoT firmware is running. Use the INCOG dashboard.");
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/output", HTTP_POST, handleOutput);
  server.on("/api/display", HTTP_POST, handleDisplay);
  server.onNotFound([]() {
    if (server.method() == HTTP_OPTIONS) handleOptions();
    else sendJson(404, "{\"ok\":false,\"error\":\"not found\"}");
  });
  server.begin();
  Serial.println("INCOG local API ready.");
}
void loop() {
  server.handleClient();
}
