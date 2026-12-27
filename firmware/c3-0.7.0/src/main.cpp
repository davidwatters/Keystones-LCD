#include <Arduino.h>
#include <esp_system.h>
#include <WiFi.h>
#include <U8g2lib.h>
#include "config.h"
#include "printer_state.h"
#include "encoder.h"
#include "moonraker.h"
#include "network_manager.h"
#include "ui.h"
#include "extras.h"
static uint32_t testDirectoryId=0,testMetadataId=0,testRevision=0,testStarted=0;
static DirectoryReply testDirectory;
static MetadataReply testMeta;

U8G2_ST7920_128X64_F_SW_SPI u8g2(
  U8G2_R0,
  LCD_SCLK,
  LCD_MOSI,
  LCD_CS,
  U8X8_PIN_NONE
);

PrinterState Printer;
static char serialLine[384];
static size_t serialUsed = 0;
static bool serialOverflow = false;
static uint32_t maxLoopMs = 0;
static uint32_t lastLoopAt = 0;
static uint32_t lastDiagAt = 0;
static bool previousWifi = false;
static void diagnostic(bool verbose = false) {
  Serial.printf("DIAG uptime=%lu heap=%u minHeap=%u loopMax=%lu wifi=%d pollAge=%lu reset=%d\n",
    millis(), ESP.getFreeHeap(), ESP.getMinFreeHeap(), (unsigned long)maxLoopMs,
    Network.isWifiConnected(), Printer.lastUpdate ? millis() - Printer.lastUpdate : 0, (int)esp_reset_reason());
  if (verbose) {
    const auto endpoint = Network.getEndpoint();
    Serial.printf("MR=%d stale=%d state=%s endpoint=%s:%u error=%s\n", Printer.moonrakerOk, Printer.stale, Printer.state.c_str(), endpoint.host.c_str(), endpoint.port, Printer.error.c_str());
    Serial.printf("RSSI=%ld dBm IP=%s frames=%lu\n", (long)WiFi.RSSI(), Network.localIP().c_str(), (unsigned long)UI.frameCount());
    Serial.printf("SSID=%s channel=%ld BSSID=%s\n", WiFi.SSID().c_str(),(long)WiFi.channel(),WiFi.BSSIDstr().c_str());
    UI.debugState();
  }
}
void handleSerialCommand(String cmd);
static void processSerial() {
  // Consume at most 32 bytes per iteration. Never wait for a newline.
  for (unsigned i = 0; i < 32 && Serial.available(); ++i) {
    char c = static_cast<char>(Serial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      if (!serialOverflow) {
        serialLine[serialUsed] = 0;
        handleSerialCommand(String(serialLine));
      } else Serial.println("ERR: line too long");
      serialUsed = 0;
      serialOverflow = false;
    } else if (!serialOverflow) {
      if (serialUsed < sizeof(serialLine) - 1) serialLine[serialUsed++] = c;
      else serialOverflow = true;
    }
  }
}

void safeBeep(uint16_t freq, uint16_t ms) {
  if (Network.isBeeperEnabled()) tone(BEEPER_PIN, freq, ms);
}

void handleSerialCommand(String cmd) {
  cmd.trim();
  if (!cmd.length()) return;

  String upper = cmd;
  upper.toUpperCase();

  if (upper == "HELP") {
    Serial.println("Commands: HELP DIAG WIFI_SCAN BROWSE_TEST NEXT QUICKSCAN FULLSCAN LIST PORTAL RESETWIFI NAME <text> HOME PAUSE RESUME CANCEL COOL PLA BELT MESH REPRINT BEEPON BEEPOFF GCODE <cmd>");
  } else if(upper=="WIFI_SCAN"){Serial.println(Network.requestWifiScan()?"WiFi scan requested":"WiFi busy");}
  else if(upper=="BROWSE_TEST"){
    testRevision=Network.getEndpoint().revision;testStarted=millis();testMetadataId=0;
    testDirectoryId=Extras.requestDirectory(testRevision,"");Serial.println("BROWSE_TEST requested");
  } else if (upper == "DIAG") diagnostic(true);
  else if (upper == "NEXT") UI.handleEncoder(1);
  else if (upper == "QUICKSCAN") Network.startQuickScan();
  else if (upper == "FULLSCAN" || upper == "SCAN") Network.startFullScan();
  else if (upper == "LIST") {
    int n = Network.getFoundPrinterCount();
    Serial.printf("Found %d printer instances\n", n);
    for (int i = 0; i < n; i++) {
      FoundPrinter fp = Network.getFoundPrinter(i);
      Serial.printf("%d: %s %s:%u\n", i + 1, fp.name.c_str(), fp.host.c_str(), fp.port);
    }
  } else if (upper == "PORTAL") Network.startConfigPortal();
  else if (upper.startsWith("NAME ")) { Network.setDeviceName(cmd.substring(5)); Serial.println("Name saved"); }
  else if (upper == "RESETWIFI") Network.resetWiFiAndSettings();
  else if (upper == "BEEPON") Network.setBeeperEnabled(true);
  else if (upper == "BEEPOFF") Network.setBeeperEnabled(false);
  else if (upper == "HOME") Moonraker.sendGcode("G28");
  else if (upper == "PAUSE") Moonraker.sendGcode("PAUSE");
  else if (upper == "RESUME") Moonraker.sendGcode("RESUME");
  else if (upper == "CANCEL") Moonraker.sendGcode("CANCEL_PRINT");
  else if (upper == "COOL") Moonraker.sendGcode("M104 S0\nM140 S0\nM107");
  else if (upper == "PLA") Moonraker.sendGcode("M104 S215\nM140 S60");
  else if (upper == "BELT") Moonraker.sendGcode("BELT_TEST");
  else if (upper == "MESH") Moonraker.sendGcode("BED_MESH");
  else if (upper == "REPRINT") {
    if (Printer.file.length()) Moonraker.sendGcode(String("SDCARD_PRINT_FILE FILENAME=\"") + Printer.file + "\"");
  } else if (upper.startsWith("GCODE ")) {
    Moonraker.sendGcode(cmd.substring(6));
  }
}

void setup() {
  Serial.begin(115200);
  delay(250);
  pinMode(BEEPER_PIN, OUTPUT);

  u8g2.begin();
  UI.begin(&u8g2, &Printer);

  // Load persisted branding and start Wi-Fi asynchronously before rendering boot screen.
  Network.begin();
  UI.showBoot("Power On", 8); delay(150);
  UI.showBoot("Encoder", 20); Encoder.begin(); delay(100);

  UI.showBoot("WiFi Setup", 35);
  Printer.wifiOk = Network.isWifiConnected();

  UI.showBoot("WiFi background", 55);
  delay(150);

  Moonraker.begin(&Printer);
  UI.showBoot("Background Net", 80); delay(150);
  UI.showBoot("Ready", 100); delay(200);
  safeBeep(2000, 60);
}

void loop() {
  const uint32_t now = millis();
  if (lastLoopAt) maxLoopMs = max(maxLoopMs, now - lastLoopAt);
  lastLoopAt = now;
  // Apply snapshots before interpreting input, so stale commands cannot be queued.
  Moonraker.update();
  Printer.wifiOk = Network.isWifiConnected();
  if (Printer.wifiOk != previousWifi) {
    Printer.stale = true;
    previousWifi = Printer.wifiOk;
    Moonraker.poll();
  }
  if (!Printer.wifiOk || Network.isPortalActive() || (Printer.lastUpdate && millis() - Printer.lastUpdate > MOONRAKER_STALE_GRACE_MS)) Printer.stale = true;
  // Input and rendering always stay in the Arduino/UI loop.
  Encoder.update();
  int d = Encoder.getDelta();
  if (d) UI.handleEncoder(d);

  ButtonEvent ev = Encoder.getButtonEvent();
  if (ev != BTN_NONE) UI.handleButton(ev);

  // Read completed command acknowledgments without waiting for HTTP.
  String result = Moonraker.takeCommandResult();
  if (result.length()) { Serial.println(result); UI.showCommandResult(result); }

  processSerial();
  static bool wifiWasScanning=false;
  if(Network.wifiScanBusy())wifiWasScanning=true;
  else if(wifiWasScanning){static WifiScanList w;if(Network.copyWifiScan(w)){Serial.printf("WIFI_SCAN ok=%d count=%u truncated=%d\n",w.ok,w.count,w.truncated);wifiWasScanning=false;}}
  if(testDirectoryId&&Extras.copyDirectory(testRevision,testDirectoryId,testDirectory)){
    int files=0,dirs=0;String first;
    for(int i=0;i<testDirectory.count;i++) if(testDirectory.entries[i].directory)dirs++;else{files++;if(!first.length())first=testDirectory.entries[i].name;}
    Serial.printf("BROWSE_TEST ok=%d dirs=%d files=%d limited=%d error=%s\n",testDirectory.ok,dirs,files,testDirectory.truncated,testDirectory.error);
    testDirectoryId=0;
    if(testDirectory.ok&&first.length()){testMetadataId=Extras.requestMetadata(testRevision,first);testStarted=millis();}
  }
  if(testMetadataId&&Extras.copyMetadata(testRevision,testMetadataId,testMeta)){
    Serial.printf("METADATA_TEST ok=%d seconds=%lu grams=%.1f error=%s\n",testMeta.ok,(unsigned long)testMeta.seconds,testMeta.filamentGrams,testMeta.error);
    testMetadataId=0;
  }
  if((testDirectoryId||testMetadataId)&&millis()-testStarted>40000){Serial.println("BROWSE_TEST timed out");testDirectoryId=testMetadataId=0;}
  if (millis() - lastDiagAt >= 15000 && Serial.availableForWrite() >= 64) {
    lastDiagAt = millis(); diagnostic();
  }

  UI.update();
  delay(1);
}
