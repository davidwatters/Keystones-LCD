#include "network_manager.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <esp_wifi.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include "bounded_response.h"

NetworkManagerKeystones Network;
static Preferences prefs;

namespace {
static const uint16_t SCAN_PORTS[] = {7125, 7126, 7127, 7128, 7129, 7130};
static const int SCAN_PORT_COUNT = sizeof(SCAN_PORTS) / sizeof(SCAN_PORTS[0]);
}

String NetworkManagerKeystones::ipToString(const IPAddress& ip) {
  return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
}

void NetworkManagerKeystones::loadSettings() {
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

void NetworkManagerKeystones::saveSettings() {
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

void NetworkManagerKeystones::saveBeeper() {
  if (!settingsMutex || xSemaphoreTake(settingsMutex, portMAX_DELAY) != pdTRUE) return;
  prefs.begin("duender", false);
  prefs.putBool("beeper", beeperEnabled);
  prefs.end();
  xSemaphoreGive(settingsMutex);
}

void NetworkManagerKeystones::begin() {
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

void NetworkManagerKeystones::wifiTaskEntry(void* arg) {
  static_cast<NetworkManagerKeystones*>(arg)->wifiTaskLoop();
}

void NetworkManagerKeystones::wifiTaskLoop() {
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
    if (wifiJoinRequested.load()) {
      wifiJoinRunning.store(true);wifiJoinRequested.store(false);runWifiConnect();wifiJoinRunning.store(false);lastTry=millis();
    } else if (wifiScanRequested.load()) {
      wifiScanRunning.store(true);wifiScanRequested.store(false);runWifiScan();wifiScanRunning.store(false);lastTry=millis();
    } else if (portalRequested.exchange(false)) {
      runPortal();
      lastTry = millis();
    } else if (WiFi.status() != WL_CONNECTED && millis() - lastTry >= 8000) {
      lastTry = millis();
      WiFi.reconnect();
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void NetworkManagerKeystones::runPortal() {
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

bool NetworkManagerKeystones::isWifiConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String NetworkManagerKeystones::localIP() {
  return isWifiConnected() ? WiFi.localIP().toString() : "0.0.0.0";
}

MoonrakerEndpoint NetworkManagerKeystones::getEndpoint() {
  MoonrakerEndpoint e{DEFAULT_MOONRAKER_HOST, DEFAULT_MOONRAKER_PORT, 0};
  if (dataMutex && xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    e.host = moonHost;
    e.port = moonPort;
    e.revision = endpointRevision;
    xSemaphoreGive(dataMutex);
  }
  return e;
}

String NetworkManagerKeystones::getMoonrakerHost() { return getEndpoint().host; }
uint16_t NetworkManagerKeystones::getMoonrakerPort() { return getEndpoint().port; }

bool NetworkManagerKeystones::setEndpoint(const String& host, uint16_t port) {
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

void NetworkManagerKeystones::setMoonrakerHost(const String& host) { setEndpoint(host, getEndpoint().port); }
void NetworkManagerKeystones::setMoonrakerPort(uint16_t port) { setEndpoint(getEndpoint().host, port); }

String NetworkManagerKeystones::getDeviceName() {
  String value = DEVICE_DISPLAY_NAME;
  if (dataMutex && xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
    value = deviceName;
    xSemaphoreGive(dataMutex);
  }
  return value.length() ? value : String(DEVICE_DISPLAY_NAME);
}

void NetworkManagerKeystones::setDeviceName(const String& name) {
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

bool NetworkManagerKeystones::isBeeperEnabled() { return beeperEnabled; }
void NetworkManagerKeystones::setBeeperEnabled(bool enabled) { beeperEnabled = enabled; saveBeeper(); }
bool NetworkManagerKeystones::toggleBeeper() { beeperEnabled = !beeperEnabled; saveBeeper(); return beeperEnabled; }

bool NetworkManagerKeystones::testMoonraker(const String& host, uint16_t port, uint16_t timeoutMs) {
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

bool NetworkManagerKeystones::getMoonrakerInfo(const String& host, FoundPrinter& out, uint16_t port, uint16_t timeoutMs) {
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

bool NetworkManagerKeystones::alreadyFound(const String& host, uint16_t port) {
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

void NetworkManagerKeystones::addPrinterIfValid(const String& host, uint16_t port, uint16_t timeoutMs) {
  if (alreadyFound(host, port)) return;

  FoundPrinter fp;
  if (!getMoonrakerInfo(host, fp, port, timeoutMs)) return;

  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    if (foundCount < KEYSTONES_MAX_PRINTERS) found[foundCount++] = fp;
    xSemaphoreGive(dataMutex);
  }
}

void NetworkManagerKeystones::startPrinterScan() { startFullScan(); }
bool NetworkManagerKeystones::startQuickScan() { return startScan(true); }
bool NetworkManagerKeystones::startFullScan() { return startScan(false); }

bool NetworkManagerKeystones::startScan(bool quick) {
  if (!scanTaskHandle || !isWifiConnected() || isWifiBusy()) return false;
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

void NetworkManagerKeystones::scanTaskEntry(void* arg) {
  static_cast<NetworkManagerKeystones*>(arg)->scanTaskLoop();
}

void NetworkManagerKeystones::scanTaskLoop() {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (scanActive.load()) runScan(scanQuickOnly.load());
    scanActive.store(false);
    scanRunning.store(false);
  }
}

void NetworkManagerKeystones::runScan(bool quickOnly) {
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

bool NetworkManagerKeystones::updatePrinterScan() { return scanActive; }
bool NetworkManagerKeystones::isPrinterScanActive() { return scanActive; }
void NetworkManagerKeystones::cancelPrinterScan() { scanCancel.store(true); }
int NetworkManagerKeystones::getScanProgress() { return scanProgress; }
int NetworkManagerKeystones::getScanCurrentHost() { return scanCurrentHost; }
uint16_t NetworkManagerKeystones::getScanCurrentPort() { return scanCurrentPort; }

int NetworkManagerKeystones::getFoundPrinterCount() {
  int count = 0;
  if (dataMutex && xSemaphoreTake(dataMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    count = foundCount;
    xSemaphoreGive(dataMutex);
  }
  return count;
}

FoundPrinter NetworkManagerKeystones::getFoundPrinter(int index) {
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

int NetworkManagerKeystones::scanPrinters(FoundPrinter* out, int maxCount) {
  startQuickScan();
  unsigned long started = millis();
  while (isPrinterScanActive() && millis() - started < 15000) vTaskDelay(pdMS_TO_TICKS(10));

  int n = min(getFoundPrinterCount(), maxCount);
  for (int i = 0; i < n; i++) out[i] = getFoundPrinter(i);
  return n;
}

bool NetworkManagerKeystones::autoScanMoonraker() {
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

bool NetworkManagerKeystones::startConfigPortal() {
  if (!wifiTaskHandle || isWifiBusy() || portalRequested.load()) return false;
  portalRequested.store(true);
  return true;
}

void NetworkManagerKeystones::resetWiFiAndSettings() {
  if (wifiTaskHandle) {
    portalCancel.store(true);
    resetRequested.store(true);
  }
}

void NetworkManagerKeystones::setSplash(uint8_t style) {
  if (style > 5) return;
  splash.store(style);
  saveSettings();
}

bool NetworkManagerKeystones::requestWifiScan(){
  if(!wifiTaskHandle||isWifiBusy()||portalRequested.load())return false;
  if(xSemaphoreTake(dataMutex,portMAX_DELAY)!=pdTRUE)return false;
  wifiList=WifiScanList{};
  wifiScanRequested.store(true);xSemaphoreGive(dataMutex);return true;
}
bool NetworkManagerKeystones::copyWifiScan(WifiScanList& out){
  if(!dataMutex||wifiScanBusy()||xSemaphoreTake(dataMutex,0)!=pdTRUE)return false;
  out=wifiList;xSemaphoreGive(dataMutex);return true;
}
void NetworkManagerKeystones::runWifiScan(){
  cancelPrinterScan();
  WifiScanList next{};
  int16_t n=WiFi.scanNetworks(false,false,false,150);
  next.ok=n>=0;
  if(n>0){
    for(int i=0;i<n&&i<255;i++){
      String ssid=WiFi.SSID((uint8_t)i);if(!ssid.length()||ssid.length()>32)continue;
      WifiAP ap{};ssid.toCharArray(ap.ssid,sizeof(ap.ssid));ap.rssi=WiFi.RSSI(i);
      ap.auth=WiFi.encryptionType(i);ap.channel=WiFi.channel(i);
      int match=-1;
      for(int j=0;j<next.count;j++)if(!strcmp(next.aps[j].ssid,ap.ssid)&&next.aps[j].auth==ap.auth){match=j;break;}
      if(match>=0){if(ap.rssi>next.aps[match].rssi)next.aps[match]=ap;continue;}
      if(next.count<KS_MAX_APS)next.aps[next.count++]=ap;
      else{
        next.truncated=true;int weak=0;
        for(int j=1;j<next.count;j++)if(next.aps[j].rssi<next.aps[weak].rssi)weak=j;
        if(ap.rssi>next.aps[weak].rssi)next.aps[weak]=ap;
      }
    }
    for(int i=1;i<next.count;i++){WifiAP ap=next.aps[i];int j=i-1;while(j>=0&&next.aps[j].rssi<ap.rssi){next.aps[j+1]=next.aps[j];j--;}next.aps[j+1]=ap;}
  }
  WiFi.scanDelete();
  if(xSemaphoreTake(dataMutex,portMAX_DELAY)==pdTRUE){wifiList=next;xSemaphoreGive(dataMutex);}
}
bool NetworkManagerKeystones::requestWifiConnect(const String& ssid,const char* pass){
  if(!wifiTaskHandle||isWifiBusy()||portalRequested.load()||!ssid.length()||ssid.length()>32||!pass||strlen(pass)>64)return false;
  if(xSemaphoreTake(dataMutex,portMAX_DELAY)!=pdTRUE)return false;
  ssid.toCharArray(wifiJoinSSID,sizeof(wifiJoinSSID));
  snprintf(wifiJoinPass,sizeof(wifiJoinPass),"%s",pass);
  ++endpointRevision; // invalidate queued printer work before Wi-Fi changes
  wifiJoinResult.store(0);wifiJoinRequested.store(true);
  xSemaphoreGive(dataMutex);return true;
}
static void clearSecret(void* p,size_t n){volatile uint8_t* v=(volatile uint8_t*)p;while(n--)*v++=0;}
void NetworkManagerKeystones::runWifiConnect(){
  cancelPrinterScan();
  char ssid[33]{},pass[65]{};
  if(xSemaphoreTake(dataMutex,portMAX_DELAY)==pdTRUE){
    memcpy(ssid,wifiJoinSSID,sizeof(ssid));memcpy(pass,wifiJoinPass,sizeof(pass));
    clearSecret(wifiJoinPass,sizeof(wifiJoinPass));xSemaphoreGive(dataMutex);
  }
  wifi_config_t oldConfig{},newConfig{};
  bool saved=esp_wifi_get_config(WIFI_IF_STA,&oldConfig)==ESP_OK;
  bool ok=false;
  if(saved&&ssid[0]){
    WiFi.setAutoReconnect(false);
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK){
      WiFi.disconnect(false,false);
      vTaskDelay(pdMS_TO_TICKS(100));
      WiFi.begin(ssid,pass[0]?pass:nullptr);
      uint32_t started=millis();
      while(millis()-started<20000){
        if(WiFi.status()==WL_CONNECTED&&WiFi.SSID()==ssid&&WiFi.localIP()!=IPAddress(0,0,0,0)){ok=true;break;}
        vTaskDelay(pdMS_TO_TICKS(100));
      }
      if(ok){
        ok=esp_wifi_get_config(WIFI_IF_STA,&newConfig)==ESP_OK&&
           esp_wifi_set_storage(WIFI_STORAGE_FLASH)==ESP_OK&&
           esp_wifi_set_config(WIFI_IF_STA,&newConfig)==ESP_OK;
      }
      if(!ok){
        WiFi.disconnect(false,false);
        esp_wifi_set_storage(WIFI_STORAGE_FLASH);
        esp_wifi_set_config(WIFI_IF_STA,&oldConfig);
        WiFi.begin();
      }
    }
    WiFi.setAutoReconnect(true);
  }
  clearSecret(pass,sizeof(pass));clearSecret(&oldConfig,sizeof(oldConfig));clearSecret(&newConfig,sizeof(newConfig));
  wifiJoinResult.store(ok?1:-1);
}
