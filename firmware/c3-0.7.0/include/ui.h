#pragma once
#include <Arduino.h>
#include <U8g2lib.h>
#include "printer_state.h"
#include "encoder.h"
#include "network_manager.h"
#include "extras.h"
#include "local_settings.h"

class KeystonesUI {
public:
  void begin(U8G2_ST7920_128X64_F_SW_SPI* display, PrinterState* state);
  void showBoot(const char* msg, int percent);
  void update();
  void handleEncoder(int delta);
  void handleButton(ButtonEvent ev);
  bool isBusy();
  uint32_t frameCount() const { return framesSent; }
  void debugState() const;
  void showCommandResult(const String& text) { setNotice(text); }
  unsigned long lastInputMs();

private:
  U8G2_ST7920_128X64_F_SW_SPI* u = nullptr;
  PrinterState* ps = nullptr;

  enum MenuId : uint8_t { MENU_MAIN, MENU_PRINT, MENU_MOTION, MENU_TEMPS, MENU_MACROS, MENU_FILES, MENU_SYSTEM, MENU_CONTROLS, MENU_SETTINGS, MENU_NETWORK, MENU_QUICK, MENU_TUNE };
   enum PageId : uint8_t { PAGE_MENU, PAGE_STATUS, PAGE_PRINT_STATUS, PAGE_MOTION, PAGE_TEMPS, PAGE_SYSTEM, PAGE_ABOUT, PAGE_IP_EDIT, PAGE_PRINTER_SCAN, PAGE_PRINTER_SELECT, PAGE_TEXT_EDIT, PAGE_SPLASH_SELECT, PAGE_MACROS, PAGE_MACRO_ACTION, PAGE_FAVORITES, PAGE_FILES, PAGE_FILE_META, PAGE_CONFIRM, PAGE_TUNE, PAGE_PROFILES, PAGE_WIFI_SCAN, PAGE_WIFI_PASS, PAGE_WIFI_PASS_ACTION, PAGE_WIFI_CONNECT, PAGE_WIFI_STATUS };

  PageId page = PAGE_STATUS;
  MenuId menu = MENU_MAIN;
  MenuId stack[8];
  uint8_t stackDepth = 0;
  int selected = 0;
  int topIndex = 0;
  unsigned long lastDraw = 0;
  unsigned long lastInput = 0;
  String notice = "";
  unsigned long noticeUntil = 0;

  uint8_t ipEdit[4] = {10, 0, 0, 154};
  uint8_t ipCursor = 0;

  static const uint8_t TEXT_EDIT_MAX = 16;
  char textEdit[TEXT_EDIT_MAX + 1] = {0};
  uint8_t textCursor = 0;
  uint8_t splashSelected = 0;

  FoundPrinter foundPrinters[KEYSTONES_MAX_PRINTERS];
  int foundPrinterCount = 0;
  int foundPrinterSelected = 0;
  int foundPrinterTop = 0;

  uint8_t lastFrame[1024]{};
  bool haveFrame = false;
  uint32_t framesSent = 0;
  uint32_t extrasRevision=0;
  PrinterCatalog catalog;
  DirectoryReply directory;
  MetadataReply fileMeta;
  uint32_t fileRequestId=0, metaRequestId=0, requestStarted=0, listRefreshAt=0;
  String folder, chosenFile, selectedMacro;
  bool catalogLoaded=false, fileLoaded=false, metaLoaded=false, macroFromFavorites=false;
  int extraSelected=0, extraTop=0, macroAction=0;
  // 0=offline 1=idle 2=heating/activity 3=printing 4=paused 5=error/other
  uint8_t quickPhase=0;
  PageId confirmReturn=PAGE_MENU;
  String confirmTitle, confirmCommand;
  uint8_t confirmKind=0, confirmGuard=0;
  uint32_t confirmRevision=0;
  bool confirmYes=false;
  int tuneValue=100, tuneMin=0, tuneMax=200, tuneStep=5;
  uint8_t tuneKind=0;
  uint8_t phase() const;
  bool live() const;
  void refreshEndpointUI();
  void homeQuick();
  void openMacros(bool favorites);
  void openFiles(const String& dir);
  void openProfiles();
  void openTune(uint8_t kind);
  void requestConfirmation(const String& title,const String& command,uint8_t kind,uint8_t guard=0);
  void runConfirmation();
  bool macroAvailable(const char* n) const;
  void navigateExtra(int d,int total);
  void renderRows(const char* title,const String* rows,int count,int selection,int top,const char* footer);
  void drawMacroList();
  void drawMacroActions();
  void drawFileList();
  void drawFileMeta();
  void drawConfirm();
  void drawTuneValue();
  void drawProfiles();
  WifiScanList wifiResults;
  bool wifiListLoaded=false;
  String wifiSelectedSSID;
  char wifiPassword[65]{};
  uint8_t wifiPasswordLen=0,wifiGroup=0,wifiChar=0,wifiAuth=0;
  int wifiAction=2;
  void openWifiScan();
  void drawWifiNetworks();
  void drawWifiPassword();
  void drawWifiActions();
  void drawWifiConnect();
  void drawWifiStatus();
  void clearWifiPassword();
  const char* wifiCharset() const;
  void chooseWifi();

  void flushDisplay();
  void drawHeader(const char* title);
  void drawFooter(const char* hint = nullptr);
  void drawMenu();
  void drawStatus();
  void drawPrintStatus();
  void drawMotion();
  void drawTemps();
  void drawSystem();
  void drawAbout();
  void drawIpEditor();
  void drawPrinterScan();
  void drawPrinterSelect();
  void drawTextEditor();
  void drawSplash(uint8_t style);
  void drawSplashSelector();
  void startPrinterScanPage(bool quick);
  void selectFoundPrinter();
  void drawProgress(int x, int y, int w, int h, int pct);
  void drawValueRow(int y, const char* left, const String& right);

  const char* const* menuItems(MenuId id, int& count);
  const char* menuTitle(MenuId id);
  void enterMenu(MenuId id);
  void goBack();
  void selectCurrent();
  void executeAction(const String& item);
  void setNotice(const String& s);
  void beep(uint16_t freq = 1800, uint16_t ms = 30);
  String clip(String s, uint8_t maxChars);
  void loadIpEditor();
  void saveIpEditor();
  void loadTextEditor();
  void saveTextEditor();
  int textCharIndex(char c);
};

extern KeystonesUI UI;
