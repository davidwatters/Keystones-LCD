#include "network_manager.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include "bounded_response.h"

NetworkManagerDuender Network;
static Preferences prefs;

namespace {
static const uint16_t SCAN_PORTS[] = {7125, 7126, 7127, 7128, 7129, 7130};
static const int SCAN_PORT_COUNT = sizeof(SCAN_PORTS) / sizeof(SCAN_PORTS[0]);
}

String NetworkManagerDuender::ipToString(const IPAddress& ip) {
  return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
}

void NetworkManagerDuender::loadSettings() {
  prefs.begin("duender", true);
  moonHost = prefs.getString("moonHost", DEFAULT_MOONRAKER_HOST);
  moonPort = prefs.getUShort("moonPort", DEFAULT_MOONRAKER_PORT);
  beeperEnabled = prefs.getBool("beeper", true);
  deviceName = prefs.getString("deviceName", DEVICE_DISPLAY_NAME);
  splash.store(min((uint8_t)5, prefs.getUChar("splash", 0)));
  if (deviceName == "DuenderOS") deviceName = DEVICE_DISPLAY_NAME;
  prefs.end();

  if (moonHost.length() < 7) moonHost = DEFAULT_MOONRAKER_HOST;
  if (moonPort == 0) moonPort = DEFAULT_MOONRAKER_PORT;
  deviceName.trim();
  if (deviceName.length() == 0) deviceName = DEVICE_DISPLAY_NAME;
  if (deviceName.length() > 16) deviceName = deviceName.substring(0, 16);
}

void NetworkManagerDuender::saveSettings() {
  if (!settingsMutex || xSemaphoreTake(settingsMutex, portMAX_DELAY) != pdTRUE) return;
  const MoonrakerEndpoint endpoint = getEndpoint();
  const String name = getDeviceName();
  prefs.begin("duender", false);
  prefs.putString("moonHost", endpoint.host);
  prefs.putUShort("moonPort", endpoint.port);
  prefs.putString("deviceName", name);
  prefs.putUChar("splash", splash.load());
  prefs.end();
  xSemaphoreGive(settingsMutex);
}

void NetworkManagerDuender::saveBeeper() {
  if (!settingsMutex || xSemaphoreTake(settingsMutex, portMAX_DELAY) != pdTRUE) return;
  prefs.begin("duender", false);
  prefs.putBool("beeper", beeperEnabled);
  prefs.end();
  xSemaphoreGive(settingsMutex);
}

void NetworkManagerDuender::begin() {
  loadSettings();
  dataMutex = xSemaphoreCreateMutex();
  settingsMutex = xSemaphoreCreateMutex();
  if (!dataMutex || !settingsMutex) {
    Serial.println("Network init: mutex allocation failed");
    return;
  }
  if (xTaskCreate(scanTaskEntry, "printer-scan", 8192, this, 1, &scanTaskHandle) != pdPASS)
    Serial.println("Network init: scan task allocation failed");
  if (xTaskCreate(wifiTaskEntry, "wifi", 10240, this, 1, &wifiTaskHandle) != pdPASS)
    Serial.println("Network init: WiFi task allocation failed");
}

void NetworkManagerDuender::wifiTaskEntry(void* arg) {
  static_cast<NetworkManagerDuender*>(arg)->wifiTaskLoop();
}

void NetworkManagerDuender::wifiTaskLoop() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  {
    WiFiManager wm;
    if (!wm.getWiFiIsSaved()) portalRequested.store(true);
    else WiFi.begin();
  }
  uint32_t lastTry = millis();
  for (;;) {
    if (resetRequested.exchange(false)) {
      WiFiManager wm;
      wm.resetSettings();
      if (settingsMutex && xSemaphoreTake(settingsMutex, portMAX_DELAY) == pdTRUE) {
        prefs.begin("duender", false);
        prefs.clear();
        prefs.end();
        xSemaphoreGive(settingsMutex);
      }
      ESP.restart();
    }
    if (portalRequested.exchange(false)) {
      runPortal();
      lastTry = millis();
    } else if (WiFi.status() != WL_CONNECTED && millis() - lastTry >= 8000) {
      lastTry = millis();
      WiFi.reconnect();
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void NetworkManagerDuender::runPortal() {
  portalActive.store(true);
  portalCancel.store(false);
  cancelPrinterScan();
  WiFiManager wm;
  wm.setConfigPortalBlocking(false);
  wm.setConnectTimeout(10);
  wm.setConnectRetries(1);
  char moonBuf[16];
  getMoonrakerHost().toCharArray(moonBuf, sizeof(moonBuf));
  WiFiManagerParameter moonParam("moon", "Moonraker IP", moonBuf, 15);
  wm.addParameter(&moonParam);
  bool saved = false;
  wm.setSaveParamsCallback([&saved]() { saved = true; });
  wm.setSaveConfigCallback([&saved]() { saved = true; });
  WiFi.setAutoReconnect(false);
  wm.startConfigPortal(SETUP_AP_NAME, SETUP_AP_PASSWORD);
  const uint32_t start = millis();
  while (wm.getConfigPortalActive() && !portalCancel.load() &&
         !resetRequested.load() && millis() - start < 240000UL) {
    wm.process();
    if (saved) {
      saved = false;
      const MoonrakerEndpoint endpoint = getEndpoint();
      setEndpoint(String(moonParam.getValue()), endpoint.port);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  if (wm.getConfigPortalActive()) wm.stopConfigPortal();
  WiFi.setAutoReconnect(true);
  if (WiFi.status() != WL_CONNECTED) WiFi.reconnect();
  portalActive.store(false);
}

bool NetworkManagerDuender::isWifiConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String NetworkManagerDuender::localIP() {
  return isWifiConnected() ? WiFi.localIP().toString() : "0.0.0.0";
}

MoonrakerEndpoint NetworkManagerDuender::getEndpoint() {
  MoonrakerEndpoint e{DEFAULT_MOONRAKER_HOST, DEFAULT_MOONRAKER_PORT, 0};
  if (dataMutex && xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    e.host = moonHost;
    e.port = moonPort;
    e.revision = endpointRevision;
    xSemaphoreGive(dataMutex);
  }
  return e;
}

String NetworkManagerDuender::getMoonrakerHost() { return getEndpoint().host; }
uint16_t NetworkManagerDuender::getMoonrakerPort() { return getEndpoint().port; }

bool NetworkManagerDuender::setEndpoint(const String& host, uint16_t port) {
  String clean = host;
  clean.trim();
  IPAddress ip;
  if (!port || !ip.fromString(clean) || !dataMutex) return false;
  bool changed = false;
  if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    if (moonHost != clean || moonPort != port) {
      moonHost = clean;
      moonPort = port;
      ++endpointRevision;
      changed = true;
    }
    xSemaphoreGive(dataMutex);
  }
  if (changed) saveSettings();
  return true;
}

void NetworkManagerDuender::setMoonrakerHost(const String& host) { setEndpoint(host, getEndpoint().port); }
void NetworkManagerDuender::setMoonrakerPort(uint16_t port) { setEndpoint(getEndpoint().host, port); }

String NetworkManagerDuender::getDeviceName() {
  String value = DEVICE_DISPLAY_NAME;
  if (dataMutex && xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    value = deviceName;
    xSemaphoreGive(dataMutex);
  }
  return value.length() ? value : String(DEVICE_DISPLAY_NAME);
}

void NetworkManagerDuender::setDeviceName(const String& name) {
  String clean = name;
  clean.trim();
  if (!clean.length()) clean = DEVICE_DISPLAY_NAME;
  if (clean.length() > 16) clean = clean.substring(0, 16);
  if (!dataMutex) return;
  if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    deviceName = clean;
    xSemaphoreGive(dataMutex);
  }
  saveSettings();
}

bool NetworkManagerDuender::isBeeperEnabled() { return beeperEnabled; }
void NetworkManagerDuender::setBeeperEnabled(bool enabled) { beeperEnabled = enabled; saveBeeper(); }
bool NetworkManagerDuender::toggleBeeper() { beeperEnabled = !beeperEnabled; saveBeeper(); return beeperEnabled; }

bool NetworkManagerDuender::testMoonraker(const String& host, uint16_t port, uint16_t timeoutMs) {
  if (!isWifiConnected()) return false;

  WiFiClient client;
  client.setTimeout(timeoutMs);
  if (!client.connect(host.c_str(), port, timeoutMs)) {
    client.stop();
    return false;
  }

  client.print(String("GET /printer/info HTTP/1.1\r\nHost: ") + host + "\r\nConnection: close\r\n\r\n");
  unsigned long start = millis();
  String head;

  while (millis() - start < timeoutMs) {
    while (client.available()) {
      char c = client.read();
      head += c;
      if (head.indexOf("HTTP/1.1 200") >= 0 || head.indexOf("HTTP/1.0 200") >= 0) {
        client.stop();
        return true;
      }
      if (head.length() > 160) {
        client.stop();
        return false;
      }
    }
    vTaskDelay(1);
  }

  client.stop();
  return false;
}

bool NetworkManagerDuender::getMoonrakerInfo(const String& host, FoundPrinter& out, uint16_t port, uint16_t timeoutMs) {
  if (!isWifiConnected() || isPortalActive()) return false;

  HTTPClient http;
  String url = String("http://") + host + ":" + String(port) + "/printer/info";
  http.setConnectTimeout(timeoutMs);
  http.setTimeout(timeoutMs);
  http.begin(url);
  int code = http.GET();

  if (code != 200) {
    http.end();
    return false;
  }

  String payload;
  bool received = readBoundedResponse(http, payload, 4096);
  http.end();
  if (!received) return false;

  JsonDocument doc;
  if (deserializeJson(doc, payload)) return false;
  JsonVariant result = doc["result"];
  if (result.isNull()) return false;

  String name = String((const char*)(result["hostname"] | ""));
  if (name.length() == 0) name = host;
  name.replace("Klipper", "");
  name.trim();
  if (name.length() == 0) name = host;
  if (name.length() > 16) name = name.substring(0, 16);

  out.name = name;
  out.host = host;
  out.port = port;
  return true;
}

bool NetworkManagerDuender::alreadyFound(const String& host, uint16_t port) {
  bool result = false;
  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    for (int i = 0; i < foundCount; i++) {
      if (found[i].host == host && found[i].port == port) {
        result = true;
        break;
      }
    }
    xSemaphoreGive(dataMutex);
  }
  return result;
}

void NetworkManagerDuender::addPrinterIfValid(const String& host, uint16_t port, uint16_t timeoutMs) {
  if (alreadyFound(host, port)) return;

  FoundPrinter fp;
  if (!getMoonrakerInfo(host, fp, port, timeoutMs)) return;

  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    if (foundCount < DUENDER_MAX_PRINTERS) found[foundCount++] = fp;
    xSemaphoreGive(dataMutex);
  }
}

void NetworkManagerDuender::startPrinterScan() { startFullScan(); }
bool NetworkManagerDuender::startQuickScan() { return startScan(true); }
bool NetworkManagerDuender::startFullScan() { return startScan(false); }

bool NetworkManagerDuender::startScan(bool quick) {
  if (!scanTaskHandle || !isWifiConnected() || isPortalActive()) return false;
  bool expected = false;
  // Cancellation does not release ownership until the worker has stopped.
  if (!scanRunning.compare_exchange_strong(expected, true)) return false;
  if (dataMutex && xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    foundCount = 0;
    xSemaphoreGive(dataMutex);
  }
  scanQuickOnly.store(quick);
  scanCancel.store(false);
  scanProgress.store(0);
  scanActive.store(true);
  xTaskNotifyGive(scanTaskHandle);
  return true;
}

void NetworkManagerDuender::scanTaskEntry(void* arg) {
  static_cast<NetworkManagerDuender*>(arg)->scanTaskLoop();
}

void NetworkManagerDuender::scanTaskLoop() {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (scanActive.load()) runScan(scanQuickOnly.load());
    scanActive.store(false);
    scanRunning.store(false);
  }
}

void NetworkManagerDuender::runScan(bool quickOnly) {
  IPAddress ip = WiFi.localIP();
  IPAddress gw = WiFi.gatewayIP();
  String prefix = String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + ".";

  static const uint8_t common[] = {
    2,3,4,5,10,20,30,40,50,60,70,80,81,82,83,84,85,90,91,92,
    100,101,102,110,120,130,140,150,151,152,153,154,155,156,
    160,170,180,190,200,201,202,210,220,230,240,250
  };

  String candidates[80];
  int candidateCount = 0;
  auto addCandidate = [&](const String& host) {
    if (host.length() < 7 || host == "0.0.0.0" || host == ip.toString()) return;
    for (int i = 0; i < candidateCount; i++) if (candidates[i] == host) return;
    if (candidateCount < 80) candidates[candidateCount++] = host;
  };

  addCandidate(getMoonrakerHost());
  addCandidate(DEFAULT_MOONRAKER_HOST);
  if (gw[3] > 0 && gw[3] < 255) addCandidate(prefix + String(gw[3]));

  const int nearRadius = 12;
  for (int n = 0; n < nearRadius * 2 + 1; n++) {
    int offset = (n == 0) ? 0 : ((n + 1) / 2) * ((n % 2) ? 1 : -1);
    int last = (int)ip[3] + offset;
    if (last > 0 && last < 255) addCandidate(prefix + String(last));
  }

  for (uint8_t value : common) addCandidate(prefix + String(value));

  int quickTargets = candidateCount * SCAN_PORT_COUNT;
  int fullTargets = 254 * SCAN_PORT_COUNT;
  int totalTargets = quickOnly ? quickTargets : quickTargets + fullTargets;
  int done = 0;

  for (int i = 0; i < candidateCount && !scanCancel.load() && isWifiConnected(); i++) {
    int octet = candidates[i].substring(candidates[i].lastIndexOf('.') + 1).toInt();
    scanCurrentHost = octet;
    for (int p = 0; p < SCAN_PORT_COUNT && !scanCancel.load() && isWifiConnected(); p++) {
      scanCurrentPort = SCAN_PORTS[p];
      addPrinterIfValid(candidates[i], SCAN_PORTS[p], QUICK_SCAN_HTTP_TIMEOUT_MS);
      done++;
      scanProgress = constrain((done * 100) / max(totalTargets, 1), 0, 100);
      vTaskDelay(1);
    }
  }

  if (!quickOnly && !scanCancel.load() && isWifiConnected()) {
    for (int last = 1; last <= 254 && !scanCancel.load() && isWifiConnected(); last++) {
      if (last == ip[3]) {
        done += SCAN_PORT_COUNT;
        continue;
      }
      String host = prefix + String(last);
      scanCurrentHost = last;
      for (int p = 0; p < SCAN_PORT_COUNT && !scanCancel.load() && isWifiConnected(); p++) {
        scanCurrentPort = SCAN_PORTS[p];
        addPrinterIfValid(host, SCAN_PORTS[p], FULL_SCAN_HTTP_TIMEOUT_MS);
        done++;
        scanProgress = constrain((done * 100) / max(totalTargets, 1), 0, 100);
        vTaskDelay(1);
      }
    }
  }

  if (!scanCancel.load() && isWifiConnected()) scanProgress.store(100);
}

bool NetworkManagerDuender::updatePrinterScan() { return scanActive; }
bool NetworkManagerDuender::isPrinterScanActive() { return scanActive; }
void NetworkManagerDuender::cancelPrinterScan() { scanCancel.store(true); }
int NetworkManagerDuender::getScanProgress() { return scanProgress; }
int NetworkManagerDuender::getScanCurrentHost() { return scanCurrentHost; }
uint16_t NetworkManagerDuender::getScanCurrentPort() { return scanCurrentPort; }

int NetworkManagerDuender::getFoundPrinterCount() {
  int count = 0;
  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    count = foundCount;
    xSemaphoreGive(dataMutex);
  }
  return count;
}

FoundPrinter NetworkManagerDuender::getFoundPrinter(int index) {
  FoundPrinter result;
  result.name = "";
  result.host = "";
  result.port = DEFAULT_MOONRAKER_PORT;

  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    if (index >= 0 && index < foundCount) result = found[index];
    xSemaphoreGive(dataMutex);
  }
  return result;
}

int NetworkManagerDuender::scanPrinters(FoundPrinter* out, int maxCount) {
  startQuickScan();
  unsigned long started = millis();
  while (isPrinterScanActive() && millis() - started < 15000) vTaskDelay(pdMS_TO_TICKS(10));

  int n = min(getFoundPrinterCount(), maxCount);
  for (int i = 0; i < n; i++) out[i] = getFoundPrinter(i);
  return n;
}

bool NetworkManagerDuender::autoScanMoonraker() {
  if (!isWifiConnected()) return false;
  if (testMoonraker(getMoonrakerHost(), getMoonrakerPort(), 180)) return true;

  startQuickScan();
  unsigned long started = millis();
  while (isPrinterScanActive() && getFoundPrinterCount() == 0 && millis() - started < 8000) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  if (getFoundPrinterCount() > 0) {
    FoundPrinter first = getFoundPrinter(0);
    setEndpoint(first.host, first.port);
    cancelPrinterScan();
    return true;
  }
  return false;
}

bool NetworkManagerDuender::startConfigPortal() {
  if (!wifiTaskHandle || portalActive.load() || portalRequested.load()) return false;
  portalRequested.store(true);
  return true;
}

void NetworkManagerDuender::resetWiFiAndSettings() {
  if (wifiTaskHandle) {
    portalCancel.store(true);
    resetRequested.store(true);
  }
}

void NetworkManagerDuender::setSplash(uint8_t style) {
  if (style > 5) return;
  splash.store(style);
  saveSettings();
}
