#pragma once
#include <Arduino.h>
#include <IPAddress.h>
#include <atomic>
#include "config.h"

#define DUENDER_MAX_PRINTERS 16

struct MoonrakerEndpoint {
  String host;
  uint16_t port;
  uint32_t revision;
};

struct FoundPrinter {
  String name;
  String host;
  uint16_t port;
};

class NetworkManagerDuender {
public:
  void begin();
  bool isWifiConnected();
  String localIP();

  MoonrakerEndpoint getEndpoint();
  bool setEndpoint(const String& host, uint16_t port);
  String getMoonrakerHost();
  uint16_t getMoonrakerPort();
  void setMoonrakerHost(const String& host);
  void setMoonrakerPort(uint16_t port);

  String getDeviceName();
  uint8_t getSplash() const { return splash.load(); }
  void setSplash(uint8_t style);
  void setDeviceName(const String& name);

  bool isBeeperEnabled();
  void setBeeperEnabled(bool enabled);
  bool toggleBeeper();

  bool testMoonraker(const String& host, uint16_t port = 7125, uint16_t timeoutMs = 180);
  bool getMoonrakerInfo(const String& host, FoundPrinter& out, uint16_t port = 7125, uint16_t timeoutMs = 220);

  // Background scan API. No HTTP work runs in the UI loop.
  void startPrinterScan();
  bool startQuickScan();
  bool startFullScan();
  bool updatePrinterScan(); // compatibility; now only reports status
  bool isPrinterScanActive();
  void cancelPrinterScan();
  int getScanProgress();
  int getScanCurrentHost();
  uint16_t getScanCurrentPort();
  int getFoundPrinterCount();
  FoundPrinter getFoundPrinter(int index);

  int scanPrinters(FoundPrinter* out, int maxCount);
  bool autoScanMoonraker();

  bool startConfigPortal();
  bool isPortalActive() const { return portalActive.load(); }
  void cancelConfigPortal() { portalCancel.store(true); }
  void resetWiFiAndSettings();

private:
  String moonHost = DEFAULT_MOONRAKER_HOST;
  uint16_t moonPort = DEFAULT_MOONRAKER_PORT;
  uint32_t endpointRevision = 1;
  bool beeperEnabled = true;
  std::atomic<uint8_t> splash{0};
  String deviceName = DEVICE_DISPLAY_NAME;

  FoundPrinter found[DUENDER_MAX_PRINTERS];
  int foundCount = 0;
  std::atomic<bool> scanActive{false};
  std::atomic<bool> scanQuickOnly{false};
  std::atomic<bool> scanCancel{false};
  std::atomic<int> scanProgress{0};
  std::atomic<int> scanCurrentHost{0};
  std::atomic<uint16_t> scanCurrentPort{0};

  SemaphoreHandle_t dataMutex = nullptr;
  TaskHandle_t scanTaskHandle = nullptr;
  TaskHandle_t wifiTaskHandle = nullptr;
  std::atomic<bool> portalActive{false};
  std::atomic<bool> portalRequested{false};
  std::atomic<bool> portalCancel{false};
  std::atomic<bool> resetRequested{false};
  std::atomic<bool> scanRunning{false};
  SemaphoreHandle_t settingsMutex = nullptr;
  static void wifiTaskEntry(void* arg);
  void wifiTaskLoop();
  void runPortal();
  bool startScan(bool quick);

  void loadSettings();
  void saveSettings();
  void saveBeeper();
  String ipToString(const IPAddress& ip);
  bool alreadyFound(const String& host, uint16_t port);
  void addPrinterIfValid(const String& host, uint16_t port, uint16_t timeoutMs);

  static void scanTaskEntry(void* arg);
  void scanTaskLoop();
  void runScan(bool quickOnly);
};

extern NetworkManagerDuender Network;
