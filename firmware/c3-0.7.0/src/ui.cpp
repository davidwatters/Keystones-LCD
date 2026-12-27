#include "ui.h"
#include "config.h"
#include "duender_logo.h"
#include "keystones_logo.h"
#include "moonraker.h"
#include "network_manager.h"
#include <WiFi.h>

KeystonesUI UI;

static const char* MAIN_ITEMS[] = {"Status","Quick Actions","Favorites","Files","Macros","Printers","Print","Motion","Temperatures","System","Settings"};
static const char* QUICK_OFFLINE[]={"Status","Connection","WiFi Networks","Printers","Settings","All menus"};
static const char* QUICK_IDLE[]={"Files","Favorites","Macros","Preheat PLA","Cooldown","Home All","Printers","All menus"};
static const char* QUICK_ACTIVE[]={"Status","Print Status","Favorites","All menus"};
static const char* QUICK_PRINT[]={"Pause","Live Tune","Print Status","Cancel","Favorites","All menus"};
static const char* QUICK_PAUSED[]={"Resume","Live Tune","Print Status","Cancel","Favorites","All menus"};
static const char* QUICK_ERROR[]={"Connection","System","Printers","All menus"};
static const char* TUNE_ITEMS[]={"Print Speed","Flow","Part Fan","Z Offset","Back"};
static const char* PRINT_ITEMS[] = {"Print Status","Live Tune","Pause","Resume","Cancel","Reprint Current","Back"};
static const char* MOTION_ITEMS[] = {"Motion Status","Home All","Home X","Home Y","Home Z","Disable Motors","Back"};
static const char* TEMP_ITEMS[] = {"Temp Status","Preheat PLA","Preheat PETG","Cooldown","Back"};
static const char* MACRO_ITEMS[] = {"BELT_TEST", "BED_MESH", "INPUT_SHAPER", "PID_HOTEND", "PID_BED", "CLEAN_NOZZLE", "LIGHTS_ON", "LIGHTS_OFF", "Back"};
static const char* FILE_ITEMS[] = {"Reprint Current", "Calibration", "Parts", "Dragonburner", "Back"};
static const char* SYSTEM_ITEMS[] = {"Connection","Restart Klipper","Restart Firmware","Emergency Stop","Back"};
static const char* CONTROL_ITEMS[] = {"Home All", "Pause", "Resume", "Cancel", "Cooldown", "Preheat PLA", "Back"};
static const char* SPLASH_NAMES[] = {"Keystones", "Duender", "Creality", "Voron", "Anycubic", "Generic"};
static const char* SETTING_ITEMS[] = {"Network","Device Name","Splash Screen","Buzzer On/Off","Beeper Test","About","Back"};
static const char* NETWORK_ITEMS[] = {"WiFi Status","WiFi Networks","Saved Printers","Quick Scan","Full Scan","Moonraker IP","WiFi Portal","Reset WiFi","Back"};

void KeystonesUI::begin(U8G2_ST7920_128X64_F_SW_SPI* display, PrinterState* state) {
  u = display;
  ps = state;
  Local.begin();
  page = PAGE_STATUS;
}

void KeystonesUI::showBoot(const char* msg, int percent) {
  u->clearBuffer();
  drawSplash(Network.getSplash());
  u->setFont(u8g2_font_6x12_tr);
  String bootName = Network.getDeviceName();
  int w = u->getStrWidth(bootName.c_str());
  if (Network.getSplash() == 0 || Network.getSplash() == 1) u->drawStr((128 - w) / 2, 49, bootName.c_str());
  u->setFont(u8g2_font_5x7_tr);
  w = u->getStrWidth(msg);
  u->drawStr((128 - w) / 2, 57, msg);
  drawProgress(18, 59, 92, 5, percent);
  flushDisplay();
}

void KeystonesUI::update() {
  if (millis() - lastDraw < UI_DRAW_INTERVAL_MS) return;
  lastDraw = millis();
  refreshEndpointUI();

  if (!ps->moonrakerOk && page != PAGE_MENU) {
    // stay usable, but show connection warning on status page
  }

  switch (page) {
    case PAGE_MENU: drawMenu(); break;
    case PAGE_STATUS: drawStatus(); break;
    case PAGE_PRINT_STATUS: drawPrintStatus(); break;
    case PAGE_MOTION: drawMotion(); break;
    case PAGE_TEMPS: drawTemps(); break;
    case PAGE_SYSTEM: drawSystem(); break;
    case PAGE_ABOUT: drawAbout(); break;
    case PAGE_PRINTER_SCAN: drawPrinterScan(); break;
    case PAGE_IP_EDIT: drawIpEditor(); break;
    case PAGE_PRINTER_SELECT: drawPrinterSelect(); break;
    case PAGE_TEXT_EDIT: drawTextEditor(); break;
    case PAGE_SPLASH_SELECT: drawSplashSelector(); break;
    case PAGE_MACROS: case PAGE_FAVORITES: drawMacroList(); break;
    case PAGE_MACRO_ACTION: drawMacroActions(); break;
    case PAGE_FILES: drawFileList(); break;
    case PAGE_FILE_META: drawFileMeta(); break;
    case PAGE_CONFIRM: drawConfirm(); break;
    case PAGE_TUNE: drawTuneValue(); break;
    case PAGE_PROFILES: drawProfiles(); break;
    case PAGE_WIFI_SCAN:drawWifiNetworks();break;
    case PAGE_WIFI_PASS:drawWifiPassword();break;
    case PAGE_WIFI_PASS_ACTION:drawWifiActions();break;
    case PAGE_WIFI_CONNECT:drawWifiConnect();break;
    case PAGE_WIFI_STATUS:drawWifiStatus();break;
  }
}

void KeystonesUI::handleEncoder(int delta) {
  if (delta == 0) return;
  lastInput = millis();
  if(page==PAGE_WIFI_SCAN){navigateExtra(delta,(wifiListLoaded?wifiResults.count:0)+1);return;}
  if(page==PAGE_WIFI_PASS){const int n=strlen(wifiCharset());wifiChar=(wifiChar+delta+n)%n;return;}
  if(page==PAGE_WIFI_PASS_ACTION){wifiAction=(wifiAction+delta+4)%4;return;}
  if(page==PAGE_WIFI_CONNECT||page==PAGE_WIFI_STATUS)return;
  if(page==PAGE_CONFIRM){confirmYes=delta>0?true:false;return;}
  if(page==PAGE_TUNE){tuneValue=constrain(tuneValue+delta*tuneStep,tuneMin,tuneMax);return;}
  if(page==PAGE_MACROS || page==PAGE_FAVORITES){navigateExtra(delta,(page==PAGE_MACROS?catalog.count:Local.favorites.count)+1);return;}
  if(page==PAGE_MACRO_ACTION){macroAction=(macroAction+delta+3)%3;return;}
  if(page==PAGE_FILES){navigateExtra(delta,(fileLoaded&&directory.ok?directory.count:0)+1);return;}
  if(page==PAGE_FILE_META)return;
  if(page==PAGE_PROFILES){navigateExtra(delta,Local.profileCount+3);return;}
  if(page==PAGE_STATUS){homeQuick();return;}
  if (page == PAGE_SPLASH_SELECT) { splashSelected = (splashSelected + delta + 6) % 6; return; }
  if (page == PAGE_TEXT_EDIT) {
    static const char CHARSET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.";
    const int charsetLen = sizeof(CHARSET) - 1;
    int idx = textCharIndex(textEdit[textCursor]);
    idx = (idx + delta) % charsetLen;
    if (idx < 0) idx += charsetLen;
    textEdit[textCursor] = CHARSET[idx];
    return;
  }
  if (page == PAGE_IP_EDIT) {
    int v = (int)ipEdit[ipCursor] + delta;
    if (v < 0) v = 255;
    if (v > 255) v = 0;
    ipEdit[ipCursor] = (uint8_t)v;
    return;
  }
  if (page == PAGE_PRINTER_SCAN) {
    return;
  }

  if (page == PAGE_PRINTER_SELECT) {
    if (foundPrinterCount <= 0) return;
    foundPrinterSelected += delta;
    if (foundPrinterSelected < 0) foundPrinterSelected = foundPrinterCount - 1;
    if (foundPrinterSelected >= foundPrinterCount) foundPrinterSelected = 0;
    if (foundPrinterSelected < foundPrinterTop) foundPrinterTop = foundPrinterSelected;
    if (foundPrinterSelected > foundPrinterTop + 2) foundPrinterTop = foundPrinterSelected - 2;
    return;
  }
  if (page != PAGE_MENU) {
    page = PAGE_MENU;
    menu = MENU_MAIN;
    stackDepth = 0;
    selected = 0;
    topIndex = 0;
    return;
  }
  int count = 0;
  menuItems(menu, count);
  selected += delta;
  if (selected < 0) selected = count - 1;
  if (selected >= count) selected = 0;
  if (selected < topIndex) topIndex = selected;
  if (selected > topIndex + 2) topIndex = selected - 2;
}

void KeystonesUI::handleButton(ButtonEvent ev) {
  if(ev==BTN_NONE)return;
  lastInput=millis();
  if(page==PAGE_WIFI_STATUS){if(ev==BTN_SHORT||ev==BTN_LONG)page=PAGE_MENU;return;}
  if(page==PAGE_WIFI_SCAN){
    if(ev==BTN_LONG){page=PAGE_MENU;return;}
    if(ev==BTN_SHORT){if(extraSelected==0)openWifiScan();else chooseWifi();}return;
  }
  if(page==PAGE_WIFI_PASS){
    if(ev==BTN_SHORT&&wifiPasswordLen<64){wifiPassword[wifiPasswordLen++]=wifiCharset()[wifiChar];wifiPassword[wifiPasswordLen]=0;}
    else if(ev==BTN_DOUBLE){wifiGroup=(wifiGroup+1)%4;wifiChar=0;}
    else if(ev==BTN_LONG){wifiAction=2;page=PAGE_WIFI_PASS_ACTION;}
    return;
  }
  if(page==PAGE_WIFI_PASS_ACTION){
    if(ev==BTN_LONG){page=PAGE_WIFI_PASS;return;}
    if(ev==BTN_SHORT){
      if(wifiAction==0){
        bool valid=wifiAuth==WIFI_AUTH_OPEN?wifiPasswordLen==0:(wifiPasswordLen>=8&&wifiPasswordLen<=63);
        if(wifiPasswordLen==64){valid=true;for(int i=0;i<64;i++)if(!isxdigit((unsigned char)wifiPassword[i]))valid=false;}
        if(!valid){setNotice("Invalid pass length");return;}
        requestConfirmation("Join WiFi?","",4,0);
      }else if(wifiAction==1){if(wifiPasswordLen)wifiPassword[--wifiPasswordLen]=0;page=PAGE_WIFI_PASS;}
      else if(wifiAction==2)page=PAGE_WIFI_PASS;
      else{clearWifiPassword();page=PAGE_WIFI_SCAN;}
    }return;
  }
  if(page==PAGE_WIFI_CONNECT){
    if(ev==BTN_SHORT||ev==BTN_LONG){if(!Network.wifiConnectBusy()){page=PAGE_MENU;setNotice(Network.wifiConnectResult()==1?"Connected":"Previous restored");}}return;
  }
  if(page==PAGE_CONFIRM){
    if(ev==BTN_SHORT){if(confirmYes)runConfirmation();else page=confirmReturn;}
    else if(ev==BTN_LONG)page=confirmReturn;return;
  }
  if(page==PAGE_TUNE){
    if(ev==BTN_SHORT){
      String cmd,title;
      if(tuneKind==0){cmd="M220 S"+String(tuneValue);title="Set speed "+String(tuneValue)+"%";}
      else if(tuneKind==1){cmd="M221 S"+String(tuneValue);title="Set flow "+String(tuneValue)+"%";}
      else if(tuneKind==2){cmd=tuneValue?"M106 S"+String(map(tuneValue,0,100,0,255)):"M107";title="Set fan "+String(tuneValue)+"%";}
      else{if(!tuneValue){page=PAGE_MENU;return;}char b[60];snprintf(b,sizeof(b),"SET_GCODE_OFFSET Z_ADJUST=%.2f MOVE=1",tuneValue*.02);cmd=b;title="Z change "+String(tuneValue*.02,2)+"mm";}
      requestConfirmation(title,cmd,1,2);
    }else if(ev==BTN_LONG)page=PAGE_MENU;return;
  }
  if(page==PAGE_MACROS||page==PAGE_FAVORITES){
    if(ev==BTN_LONG){page=PAGE_MENU;return;}
    if(ev==BTN_SHORT){
      int n=page==PAGE_MACROS?catalog.count:Local.favorites.count;
      if(extraSelected==n){if(page==PAGE_MACROS){catalogLoaded=false;catalog.count=0;extraSelected=extraTop=0;Extras.requestCatalog();setNotice("Refreshing macros");}else openMacros(false);return;}
      if(extraSelected<0||extraSelected>=n)return;
      macroFromFavorites=page==PAGE_FAVORITES;
      selectedMacro=macroFromFavorites?Local.favorites.names[extraSelected]:catalog.macros[extraSelected];
      macroAction=0;page=PAGE_MACRO_ACTION;
    } return;
  }
  if(page==PAGE_MACRO_ACTION){
    if(ev==BTN_LONG||(ev==BTN_SHORT&&macroAction==2)){page=macroFromFavorites?PAGE_FAVORITES:PAGE_MACROS;return;}
    if(ev==BTN_SHORT&&macroAction==0){
      if(!macroAvailable(selectedMacro.c_str())){setNotice("Macro not discovered");return;}
      if(phase()!=1){setNotice("Idle printer required");return;}
      requestConfirmation("Run "+selectedMacro,selectedMacro,1,1);
    }else if(ev==BTN_SHORT&&macroAction==1){
      if(!macroAvailable(selectedMacro.c_str())&&!Local.isFavorite(selectedMacro.c_str())){setNotice("Macro not available");return;}
      bool was=Local.isFavorite(selectedMacro.c_str());setNotice(Local.toggleFavorite(selectedMacro.c_str())?(was?"Favorite removed":"Favorite saved"):"Favorites full");
      page=macroFromFavorites?PAGE_FAVORITES:PAGE_MACROS;extraSelected=extraTop=0;
    }return;
  }
  if(page==PAGE_FILES){
    if(ev==BTN_LONG){if(folder.length()){int pos=folder.lastIndexOf('/');openFiles(pos<0?"":folder.substring(0,pos));}else page=PAGE_MENU;return;}
    if(ev==BTN_SHORT){
      if(extraSelected==0){if(folder.length()){int pos=folder.lastIndexOf('/');openFiles(pos<0?"":folder.substring(0,pos));}else if(!fileLoaded||!directory.ok)openFiles(folder);else page=PAGE_MENU;return;}
      int i=extraSelected-1;if(!fileLoaded||!directory.ok||i<0||i>=directory.count)return;
      const auto& e=directory.entries[i];String full=folder.length()?folder+"/"+e.name:String(e.name);
      if(full.length()>KS_PATH_LEN){setNotice("Path too long");return;}
      if(e.directory)openFiles(full);
      else{chosenFile=full;metaLoaded=false;metaRequestId=Extras.requestMetadata(extrasRevision,chosenFile);requestStarted=millis();page=PAGE_FILE_META;}
    }return;
  }
  if(page==PAGE_FILE_META){
    if(ev==BTN_LONG){page=PAGE_FILES;return;}
    if(ev==BTN_SHORT){if(phase()!=1){setNotice("Idle printer required");return;}requestConfirmation("Start print?",chosenFile,2,1);}return;
  }
  if(page==PAGE_PROFILES){
    if(ev==BTN_LONG){page=PAGE_MENU;return;}
    if(ev==BTN_SHORT){
      if(extraSelected<(int)Local.profileCount){
        auto& prof=Local.profiles[extraSelected];
        if(Network.setEndpoint(prof.host,prof.port)){Moonraker.poll();page=PAGE_STATUS;setNotice("Printer selected");}
      }else if(extraSelected==Local.profileCount)startPrinterScanPage(true);
      else if(extraSelected==Local.profileCount+1){const auto ep=Network.getEndpoint();setNotice(Local.remember(ep,Network.getDeviceName().c_str())?"Printer saved":"Profiles full/invalid");}
      else page=PAGE_MENU;
    }return;
  }
  if(page==PAGE_SPLASH_SELECT){
    if(ev==BTN_SHORT){Network.setSplash(splashSelected);page=PAGE_MENU;setNotice("Splash saved");}
    else if(ev==BTN_LONG)page=PAGE_MENU;return;
  }
  if(ev==BTN_DOUBLE&&page!=PAGE_TEXT_EDIT&&page!=PAGE_IP_EDIT){
    if(page==PAGE_PRINTER_SCAN)Network.cancelPrinterScan();
    menu=MENU_MAIN;stackDepth=0;selected=topIndex=0;openMacros(true);return;
  }
  if(page==PAGE_TEXT_EDIT){
    if(ev==BTN_SHORT){textCursor=(textCursor+1)%TEXT_EDIT_MAX;}else if(ev==BTN_LONG)saveTextEditor();return;
  }
  if(page==PAGE_IP_EDIT){
    if(ev==BTN_SHORT){if(ipCursor<3)ipCursor++;else saveIpEditor();}else if(ev==BTN_LONG)saveIpEditor();return;
  }
  if(page==PAGE_PRINTER_SCAN){if(ev==BTN_LONG){Network.cancelPrinterScan();page=PAGE_MENU;setNotice("Scan stopped");}return;}
  if(page==PAGE_PRINTER_SELECT){if(ev==BTN_SHORT)selectFoundPrinter();else if(ev==BTN_LONG)page=PAGE_MENU;return;}
  if(ev==BTN_LONG){if(page==PAGE_MENU)goBack();else{page=PAGE_MENU;menu=MENU_MAIN;stackDepth=0;selected=topIndex=0;}return;}
  if(ev==BTN_SHORT){if(page==PAGE_STATUS)homeQuick();else if(page==PAGE_MENU)selectCurrent();else {page=PAGE_MENU;menu=MENU_MAIN;stackDepth=0;selected=topIndex=0;}}
}

const char* const* KeystonesUI::menuItems(MenuId id, int& count) {
  switch(id){
    case MENU_QUICK:
      switch(quickPhase){
        case 1:count=sizeof(QUICK_IDLE)/sizeof(*QUICK_IDLE);return QUICK_IDLE;
        case 2:count=sizeof(QUICK_ACTIVE)/sizeof(*QUICK_ACTIVE);return QUICK_ACTIVE;
        case 3:count=sizeof(QUICK_PRINT)/sizeof(*QUICK_PRINT);return QUICK_PRINT;
        case 4:count=sizeof(QUICK_PAUSED)/sizeof(*QUICK_PAUSED);return QUICK_PAUSED;
        case 5:count=sizeof(QUICK_ERROR)/sizeof(*QUICK_ERROR);return QUICK_ERROR;
        default:count=sizeof(QUICK_OFFLINE)/sizeof(*QUICK_OFFLINE);return QUICK_OFFLINE;
      }
    case MENU_TUNE: count=sizeof(TUNE_ITEMS)/sizeof(*TUNE_ITEMS);return TUNE_ITEMS;
    case MENU_PRINT: count = sizeof(PRINT_ITEMS)/sizeof(PRINT_ITEMS[0]); return PRINT_ITEMS;
    case MENU_MOTION: count = sizeof(MOTION_ITEMS)/sizeof(MOTION_ITEMS[0]); return MOTION_ITEMS;
    case MENU_TEMPS: count = sizeof(TEMP_ITEMS)/sizeof(TEMP_ITEMS[0]); return TEMP_ITEMS;
    case MENU_MACROS: count = sizeof(MACRO_ITEMS)/sizeof(MACRO_ITEMS[0]); return MACRO_ITEMS;
    case MENU_FILES: count = sizeof(FILE_ITEMS)/sizeof(FILE_ITEMS[0]); return FILE_ITEMS;
    case MENU_SYSTEM: count = sizeof(SYSTEM_ITEMS)/sizeof(SYSTEM_ITEMS[0]); return SYSTEM_ITEMS;
    case MENU_CONTROLS: count = sizeof(CONTROL_ITEMS)/sizeof(CONTROL_ITEMS[0]); return CONTROL_ITEMS;
    case MENU_SETTINGS: count = sizeof(SETTING_ITEMS)/sizeof(SETTING_ITEMS[0]); return SETTING_ITEMS;
    case MENU_NETWORK: count = sizeof(NETWORK_ITEMS)/sizeof(NETWORK_ITEMS[0]); return NETWORK_ITEMS;
    case MENU_MAIN:
    default: count = sizeof(MAIN_ITEMS)/sizeof(MAIN_ITEMS[0]); return MAIN_ITEMS;
  }
}

const char* KeystonesUI::menuTitle(MenuId id) {
  switch (id) {
    case MENU_QUICK:return "QUICK";
    case MENU_TUNE:return "TUNE";
    case MENU_PRINT: return "PRINT";
    case MENU_MOTION: return "MOTION";
    case MENU_TEMPS: return "TEMPS";
    case MENU_MACROS: return "MACROS";
    case MENU_FILES: return "FILES";
    case MENU_SYSTEM: return "SYSTEM";
    case MENU_CONTROLS: return "CONTROL";
    case MENU_SETTINGS: return "SETTINGS";
    case MENU_NETWORK: return "NETWORK";
    case MENU_MAIN:
    default: return "MENU";
  }
}

void KeystonesUI::enterMenu(MenuId id) {
  if (stackDepth < 8) stack[stackDepth++] = menu;
  menu = id;
  selected = 0;
  topIndex = 0;
  page = PAGE_MENU;
}

void KeystonesUI::goBack() {
  if (stackDepth > 0) {
    menu = stack[--stackDepth];
    selected = 0;
    topIndex = 0;
    page = PAGE_MENU;
  } else {
    page = PAGE_STATUS;
  }
}

void KeystonesUI::selectCurrent() {
  int count=0;const char* const* items=menuItems(menu,count);
  if(selected<0||selected>=count){selected=topIndex=0;return;}
  String item=items[selected];
  if(item=="Back"){goBack();return;}
  if(item=="All menus"){menu=MENU_MAIN;stackDepth=0;selected=topIndex=0;return;}
  if(item=="Status"){page=PAGE_STATUS;return;}
  if(item=="Quick Actions"){homeQuick();return;}
  if(item=="Print"){enterMenu(MENU_PRINT);return;}
  if(item=="Motion"){enterMenu(MENU_MOTION);return;}
  if(item=="Temperatures"){enterMenu(MENU_TEMPS);return;}
  if(item=="Macros"){openMacros(false);return;}
  if(item=="Favorites"){openMacros(true);return;}
  if(item=="Files"){openFiles("");return;}
  if(item=="Printers"||item=="Saved Printers"){openProfiles();return;}
  if(item=="System"){enterMenu(MENU_SYSTEM);return;}
  if(item=="Settings"){enterMenu(MENU_SETTINGS);return;}
  if(item=="Live Tune"){if(phase()!=3&&phase()!=4){setNotice("No active print");return;}enterMenu(MENU_TUNE);return;}
  if(item=="Print Speed"){openTune(0);return;}
  if(item=="Flow"){openTune(1);return;}
  if(item=="Part Fan"){openTune(2);return;}
  if(item=="Z Offset"){openTune(3);return;}
  if(item=="Print Status"){page=PAGE_PRINT_STATUS;return;}
  if(item=="Motion Status"){page=PAGE_MOTION;return;}
  if(item=="Temp Status"){page=PAGE_TEMPS;return;}
  if(item=="Connection"||item=="System Status"){page=PAGE_SYSTEM;return;}
  if(item=="About"){page=PAGE_ABOUT;return;}
  if(item=="Network"){enterMenu(MENU_NETWORK);return;}
  if(item=="WiFi Networks"){openWifiScan();return;}
  if(item=="WiFi Status"){page=PAGE_WIFI_STATUS;return;}
  if(item=="Quick Scan"){startPrinterScanPage(true);return;}
  if(item=="Full Scan"){startPrinterScanPage(false);return;}
  if(item=="Moonraker IP"){loadIpEditor();page=PAGE_IP_EDIT;return;}
  if(item=="Splash Screen"){splashSelected=Network.getSplash();page=PAGE_SPLASH_SELECT;return;}
  if(item=="Device Name"){loadTextEditor();page=PAGE_TEXT_EDIT;return;}
  executeAction(item);
}

void KeystonesUI::executeAction(const String& item) {
  String g;uint8_t guard=1;
  if(item=="WiFi Portal"){setNotice(Network.startConfigPortal()?"Portal requested":"Portal busy");return;}
  if(item=="Reset WiFi"){requestConfirmation("Reset WiFi?","",3,0);return;}
  if(item=="Buzzer On/Off"){setNotice(Network.toggleBeeper()?"Buzzer On":"Buzzer Off");return;}
  if(item=="Beeper Test"){beep(2200,80);setNotice("Beep");return;}
  if(item=="Emergency Stop"){bool ok=Moonraker.emergencyStop();setNotice(ok?"ESTOP queued":"ESTOP NOT SENT");return;}
  if(!live()){setNotice("Printer not current");return;}
  if(item=="Pause"){if(phase()!=3){setNotice("Not printing");return;}setNotice(Moonraker.sendGcode("PAUSE",2)?"Pause queued":"Not sent");return;}
  if(item=="Resume"){if(phase()!=4){setNotice("Not paused");return;}g="RESUME";guard=2;}
  else if(item=="Cancel"){if(phase()!=3&&phase()!=4){setNotice("No active print");return;}g="CANCEL_PRINT";guard=2;}
  else if(item=="Reprint Current"){if(phase()!=1||!ps->file.length()){setNotice("No idle print file");return;}requestConfirmation("Reprint?",ps->file,2,1);return;}
  else if(item=="Home All")g="G28";
  else if(item=="Home X")g="G28 X";
  else if(item=="Home Y")g="G28 Y";
  else if(item=="Home Z")g="G28 Z";
  else if(item=="Disable Motors")g="M84";
  else if(item=="Preheat PLA")g=ps->bedPresent?"M104 S215\nM140 S60":"M104 S215";
  else if(item=="Preheat PETG")g=ps->bedPresent?"M104 S240\nM140 S75":"M104 S240";
  else if(item=="Cooldown")g="TURN_OFF_HEATERS";
  else if(item=="Restart Klipper")g="RESTART";
  else if(item=="Restart Firmware")g="FIRMWARE_RESTART";
  else{setNotice("Not available");return;}
  if(guard==1&&phase()!=1){setNotice("Idle printer required");return;}
  requestConfirmation(item+"?",g,1,guard);
}

void KeystonesUI::drawHeader(const char* title) {
  u->setDrawColor(1);
  u->drawBox(0, 0, 128, 11);
  u->setDrawColor(0);
  u->setFont(u8g2_font_6x12_tr);

  String right = title ? String(title) : String("");
  int rightWidth = u->getStrWidth(right.c_str());

  // The left label is configurable in config.h. Trim it only when needed so
  // long printer names cannot overlap the live state/page title on the right.
  String left = Network.getDeviceName();
  const int maxLeftWidth = max(0, 120 - rightWidth);
  while (left.length() > 0 && u->getStrWidth(left.c_str()) > maxLeftWidth) {
    left.remove(left.length() - 1);
  }

  u->drawStr(2, 9, left.c_str());
  u->drawStr(126 - rightWidth, 9, right.c_str());
  u->setDrawColor(1);
}

void KeystonesUI::drawFooter(const char* hint) {
  u->drawHLine(0, 53, 128);
  u->setFont(u8g2_font_5x7_tr);
  if (notice.length() && (int32_t)(noticeUntil - millis()) > 0) {
    u->drawStr(1, 63, clip(notice, 25).c_str());
  } else if (hint) {
    u->drawStr(1, 63, hint);
  } else {
    u->drawStr(1, 63, "Press=OK  Hold=Back");
  }
}

void KeystonesUI::drawMenu() {
  int count = 0;
  const char* const* items = menuItems(menu, count);
  u->clearBuffer();
  drawHeader(menuTitle(menu));
  u->setFont(u8g2_font_6x12_tr);

  for (int row = 0; row < 3; row++) {
    int idx = topIndex + row;
    if (idx >= count) break;
    int y = 24 + row * 14;
    if (idx == selected) {
      u->drawBox(0, y - 11, 128, 13);
      u->setDrawColor(0);
      u->drawStr(2, y, "> ");
      u->drawStr(14, y, clip(items[idx], 18).c_str());
      u->setDrawColor(1);
    } else {
      u->drawStr(14, y, clip(items[idx], 18).c_str());
    }
  }

  char buf[28];
  snprintf(buf, sizeof(buf), "%d/%d", selected + 1, count);
  drawFooter(buf);
  flushDisplay();
}

void KeystonesUI::drawProgress(int x, int y, int w, int h, int pct) {
  pct = constrain(pct, 0, 100);
  u->drawFrame(x, y, w, h);
  int fill = map(pct, 0, 100, 0, w - 2);
  if (fill > 0) u->drawBox(x + 1, y + 1, fill, h - 2);
}

void KeystonesUI::drawStatus() {
  u->clearBuffer();
  bool wifi=ps->wifiOk,mr=ps->moonrakerOk,printing=ps->state=="printing",paused=ps->state=="paused";
  bool heating=live()&&(ps->hotendTarget>ps->hotendTemp+5||(ps->bedPresent&&ps->bedTarget>ps->bedTemp+5));
  const char* title=Network.isPortalActive()?"WIFI SETUP":!wifi?"NO WIFI":!mr?"OFFLINE":ps->stale?"RETRYING":printing?"PRINTING":paused?"PAUSED":phase()==5?"ERROR":heating?"HEATING":phase()==2?"ACTIVE":"READY";
  drawHeader(title);u->setFont(u8g2_font_5x7_tr);char b[40];
  if(ps->lastUpdate){
    snprintf(b,sizeof(b),"H %.0f/%.0f",ps->hotendTemp,ps->hotendTarget);u->drawStr(1,21,b);
    if(ps->bedPresent){snprintf(b,sizeof(b),"B %.0f/%.0f",ps->bedTemp,ps->bedTarget);u->drawStr(67,21,b);}
  }else u->drawStr(1,21,"Waiting for status");
  if(Network.isPortalActive()){u->drawStr(1,35,SETUP_AP_NAME);u->drawStr(1,46,"Connect to setup WiFi");}
  else if(!wifi||!mr||ps->stale){
    u->drawStr(1,35,!wifi?"WiFi disconnected":!mr?"Server offline":"Last readings stale");
    snprintf(b,sizeof(b),"%s:%u",Network.getMoonrakerHost().c_str(),Network.getMoonrakerPort());u->drawStr(1,46,clip(b,25).c_str());
  }else if(printing||paused){
    u->drawStr(1,30,clip(ps->file.length()?ps->file:"Print job",25).c_str());
    drawProgress(1,33,97,8,ps->progress);snprintf(b,sizeof(b),"%d%%",ps->progress);u->drawStr(101,40,b);
    if(ps->totalLayers>0)snprintf(b,sizeof(b),"Layer %d/%d",ps->currentLayer,ps->totalLayers);
    else if(ps->progress>=5&&ps->progress<100&&ps->printSeconds>60){
      uint32_t min=(uint32_t)(ps->printSeconds*(100.0f-ps->progress)/ps->progress/60.0f);
      snprintf(b,sizeof(b),"Est. %luh %lum left",(unsigned long)min/60,(unsigned long)min%60);
    }else snprintf(b,sizeof(b),"%s",paused?"Paused":"Calculating ETA");
    u->drawStr(1,50,b);
  }else if(phase()==5){
    u->drawStr(1,35,"Printer needs attention");u->drawStr(1,46,clip(ps->message.length()?ps->message:ps->state,25).c_str());
  }else if(heating||phase()==2){
    u->drawStr(1,35,clip(ps->message.length()?ps->message:(heating?"Heating":"Running macro"),25).c_str());u->drawStr(1,46,"Press for controls");
  }else{
    u->setFont(u8g2_font_7x14B_tr);const char* text=ps->state=="complete"?"COMPLETE":"READY";u->drawStr((128-u->getStrWidth(text))/2,39,text);
    u->setFont(u8g2_font_5x7_tr);u->drawStr(10,49,"PRESS KNOB FOR MENU");
  }
  u->drawHLine(0,53,128);u->setFont(u8g2_font_5x7_tr);
  if(notice.length()&&(int32_t)(noticeUntil-millis())>0)u->drawStr(1,63,clip(notice,25).c_str());
  else{snprintf(b,sizeof(b),"%lddBm %s  2x:FAV",(long)(wifi?((int)WiFi.RSSI()/5)*5:0),live()?"OK":"--");u->drawStr(1,63,b);}
  flushDisplay();
}

void KeystonesUI::drawPrintStatus() {
  u->clearBuffer();
  drawHeader("PRINT");
  u->setFont(u8g2_font_6x12_tr);
  u->drawStr(0, 23, clip(ps->file.length() ? ps->file : "No active file", 21).c_str());
  u->drawStr(0, 36, clip(ps->message.length() ? ps->message : ps->state, 21).c_str());
  drawProgress(0, 42, 100, 9, ps->progress);
  char b[12]; snprintf(b, sizeof(b), "%d%%", ps->progress); u->drawStr(104, 51, b);
  drawFooter();
  flushDisplay();
}

void KeystonesUI::drawMotion() {
  u->clearBuffer();
  drawHeader("MOTION");
  u->setFont(u8g2_font_6x12_tr);
  char b[32];
  snprintf(b, sizeof(b), "X %7.2f", ps->x); u->drawStr(0, 23, b);
  snprintf(b, sizeof(b), "Y %7.2f", ps->y); u->drawStr(0, 35, b);
  snprintf(b, sizeof(b), "Z %7.2f", ps->z); u->drawStr(0, 47, b);
  snprintf(b, sizeof(b), "Speed %.0f%%", ps->speedFactor);
  drawFooter(b);
  flushDisplay();
}

void KeystonesUI::drawTemps() {
  u->clearBuffer();
  drawHeader("TEMPS");
  u->setFont(u8g2_font_6x12_tr);
  char b[32];
  snprintf(b, sizeof(b), "Hotend %3.0f / %3.0f", ps->hotendTemp, ps->hotendTarget); u->drawStr(0, 23, b);
  snprintf(b, sizeof(b), "Bed    %3.0f / %3.0f", ps->bedTemp, ps->bedTarget); u->drawStr(0, 35, b);
  snprintf(b, sizeof(b), "Fan    %3.0f%%", ps->fanPercent); u->drawStr(0, 47, b);
  drawFooter();
  flushDisplay();
}

void KeystonesUI::drawSystem() {
  u->clearBuffer();drawHeader("LINK");u->setFont(u8g2_font_5x7_tr);char b[32];
  snprintf(b,sizeof(b),"WiFi %s %ld dBm",ps->wifiOk?"OK":"OFF",(long)(ps->wifiOk?WiFi.RSSI():0));u->drawStr(1,22,b);
  snprintf(b,sizeof(b),"MR %s age %lus",live()?"OK":ps->stale?"STALE":"OFF",(unsigned long)(ps->lastUpdate?(millis()-ps->lastUpdate)/1000:0));u->drawStr(1,34,b);
  String endpoint=Network.getMoonrakerHost()+":"+String(Network.getMoonrakerPort());u->drawStr(1,46,clip(endpoint,25).c_str());
  drawFooter(ps->error.length()?clip(ps->error,25).c_str():"Hold=back");flushDisplay();
}

void KeystonesUI::drawAbout() {
  u->clearBuffer();
  drawHeader("ABOUT");
  u->setFont(u8g2_font_6x12_tr);
  u->drawStr(0, 22, "Keystones " KEYSTONES_VERSION);
  u->drawStr(0, 34, "Universal Klipper");
  u->drawStr(0, 46, "By Stones");
  drawFooter(Network.getMoonrakerHost().c_str());
  flushDisplay();
}

void KeystonesUI::loadIpEditor() {
  String host = Network.getMoonrakerHost();
  int parts[4] = {0, 0, 0, 0};
  sscanf(host.c_str(), "%d.%d.%d.%d", &parts[0], &parts[1], &parts[2], &parts[3]);
  for (int i = 0; i < 4; i++) ipEdit[i] = constrain(parts[i], 0, 255);
  ipCursor = 0;
}

void KeystonesUI::saveIpEditor() {
  String host = String(ipEdit[0]) + "." + String(ipEdit[1]) + "." + String(ipEdit[2]) + "." + String(ipEdit[3]);
  if (!Network.setEndpoint(host, Network.getMoonrakerPort())) { setNotice("Invalid IP"); return; }
  Moonraker.poll();
  setNotice("Saved " + host);
  page = PAGE_MENU;
}

void KeystonesUI::drawIpEditor() {
  u->clearBuffer();
  drawHeader("MOON IP");
  u->setFont(u8g2_font_6x12_tr);
  u->drawStr(0, 23, "Moonraker IP");

  char buf[24];
  snprintf(buf, sizeof(buf), "%03d.%03d.%03d.%03d", ipEdit[0], ipEdit[1], ipEdit[2], ipEdit[3]);
  u->setFont(u8g2_font_7x14B_tr);
  u->drawStr(0, 42, buf);

  int x = ipCursor * 28 + 7;
  u->drawHLine(x, 45, 14);
  drawFooter("Turn=Edit Press=Next");
  flushDisplay();
}


int KeystonesUI::textCharIndex(char c) {
  static const char CHARSET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.";
  for (int i = 0; CHARSET[i] != '\0'; i++) {
    if (CHARSET[i] == c) return i;
  }
  return 0;
}

void KeystonesUI::loadTextEditor() {
  String name = Network.getDeviceName();
  memset(textEdit, ' ', TEXT_EDIT_MAX);
  textEdit[TEXT_EDIT_MAX] = '\0';
  for (uint8_t i = 0; i < TEXT_EDIT_MAX && i < name.length(); i++) {
    textEdit[i] = name[i];
  }
  textCursor = 0;
}

void KeystonesUI::saveTextEditor() {
  String name(textEdit);
  name.trim();
  if (name.length() == 0) name = DEVICE_DISPLAY_NAME;
  Network.setDeviceName(name);
  setNotice("Saved: " + name);
  page = PAGE_MENU;
}

void KeystonesUI::drawTextEditor() {
  u->clearBuffer();
  drawHeader("NAME");

  u->setFont(u8g2_font_5x7_tr);
  u->drawStr(1, 20, "DEVICE DISPLAY NAME");

  // Draw the 16-character editor in two groups for readability.
  u->setFont(u8g2_font_6x12_tr);
  char first[9];
  char second[9];
  memcpy(first, textEdit, 8); first[8] = '\0';
  memcpy(second, textEdit + 8, 8); second[8] = '\0';
  u->drawStr(8, 35, first);
  u->drawStr(72, 35, second);

  int cursorX = textCursor < 8 ? 8 + textCursor * 6 : 72 + (textCursor - 8) * 6;
  u->drawHLine(cursorX, 39, 5);

  u->setFont(u8g2_font_5x7_tr);
  char pos[28];
  snprintf(pos, sizeof(pos), "CHAR %d/%d  HOLD=SAVE", textCursor + 1, TEXT_EDIT_MAX);
  u->drawStr(1, 49, pos);
  drawFooter("Turn=Char  OK=Next");
  flushDisplay();
}

void KeystonesUI::startPrinterScanPage(bool quick) {
  foundPrinterCount = 0;
  foundPrinterSelected = 0;
  foundPrinterTop = 0;
  const bool started = quick ? Network.startQuickScan() : Network.startFullScan();
  if (!started) { setNotice("Scan busy/offline"); return; }
  page = PAGE_PRINTER_SCAN;
  setNotice(quick ? "Quick scan" : "Full scan");
}

void KeystonesUI::drawPrinterScan() {
  // Scanning runs in a background task; this page only reads progress/results.
  foundPrinterCount = min(Network.getFoundPrinterCount(), KEYSTONES_MAX_PRINTERS);

  if (!Network.isPrinterScanActive()) {
    for (int i = 0; i < foundPrinterCount; i++) foundPrinters[i] = Network.getFoundPrinter(i);
    page = PAGE_PRINTER_SELECT;
    setNotice(foundPrinterCount ? String("Found ") + String(foundPrinterCount) : "None found");
    return;
  }

  u->clearBuffer();
  drawHeader("SCAN");
  u->setFont(u8g2_font_6x12_tr);
  u->drawStr(0, 24, "Finding Klipper...");
  char b[32];
  snprintf(b, sizeof(b), "Found: %d", foundPrinterCount);
  u->drawStr(0, 37, b);
  snprintf(b, sizeof(b), ".%d:%u", Network.getScanCurrentHost(), Network.getScanCurrentPort());
  u->drawStr(66, 37, b);
  drawProgress(0, 44, 128, 8, Network.getScanProgress());
  drawFooter("Hold = stop");
  flushDisplay();
}

void KeystonesUI::selectFoundPrinter() {
  if (foundPrinterCount <= 0) {
    page = PAGE_MENU;
    return;
  }
  FoundPrinter& fp = foundPrinters[foundPrinterSelected];
  if (!Network.setEndpoint(fp.host, fp.port)) { setNotice("Invalid endpoint"); return; }
  Local.remember(Network.getEndpoint(),fp.name.c_str());
  setNotice(String("Saved ") + fp.host + ":" + String(fp.port));
  Moonraker.poll();
  page = PAGE_STATUS;
}

void KeystonesUI::drawPrinterSelect() {
  u->clearBuffer();
  drawHeader("PRINTERS");
  u->setFont(u8g2_font_6x12_tr);

  if (foundPrinterCount <= 0) {
    u->drawStr(0, 28, "No printers found");
    u->drawStr(0, 42, "Hold = back");
    drawFooter("Try manual IP");
    flushDisplay();
    return;
  }

  for (int row = 0; row < 3; row++) {
    int idx = foundPrinterTop + row;
    if (idx >= foundPrinterCount) break;
    int y = 24 + row * 14;
    String label = foundPrinters[idx].name;
    String suffix = ":" + String(foundPrinters[idx].port);
    if (label == foundPrinters[idx].host) {
      label = foundPrinters[idx].host.substring(foundPrinters[idx].host.lastIndexOf('.') + 1) + suffix;
    } else {
      label = label + suffix;
    }

    if (idx == foundPrinterSelected) {
      u->drawBox(0, y - 11, 128, 13);
      u->setDrawColor(0);
      u->drawStr(2, y, ">");
      u->drawStr(14, y, clip(label, 18).c_str());
      u->setDrawColor(1);
    } else {
      u->drawStr(14, y, clip(label, 18).c_str());
    }
  }

  char buf[28];
  snprintf(buf, sizeof(buf), "%d/%d OK=Save", foundPrinterSelected + 1, foundPrinterCount);
  drawFooter(buf);
  flushDisplay();
}

void KeystonesUI::beep(uint16_t freq, uint16_t ms) {
  if (Network.isBeeperEnabled()) tone(BEEPER_PIN, freq, ms);
}

void KeystonesUI::setNotice(const String& s) {
  notice = s;
  noticeUntil = millis() + 1600;
  beep(1800, 35);
}

bool KeystonesUI::isBusy() {
  // Busy means do not do Moonraker HTTP polling. Keep encoder/UI responsive.
  return page == PAGE_PRINTER_SCAN || page == PAGE_IP_EDIT || page == PAGE_TEXT_EDIT || page == PAGE_MENU || page == PAGE_PRINTER_SELECT;
}

unsigned long KeystonesUI::lastInputMs() {
  return lastInput;
}

String KeystonesUI::clip(String s, uint8_t maxChars) {
  if (s.length() <= maxChars) return s;
  return s.substring(0, maxChars - 1) + "~";
}

// Original monochrome drawings for printer-family options; no external logos.
void KeystonesUI::drawSplash(uint8_t style) {
  if (style == 0) {
    u->drawXBMP((128 - KEYSTONES_LOGO_W) / 2, 0, KEYSTONES_LOGO_W, KEYSTONES_LOGO_H, keystonesLogo);
    return;
  }
  if (style == 1) {
    u->drawXBMP(28, 0, DUENDER_LOGO_W, DUENDER_LOGO_H, duenderLogo);
    return;
  }
  u->setFont(u8g2_font_7x14B_tr);
  const char* name = SPLASH_NAMES[style < 6 ? style : 0];
  const int width = u->getStrWidth(name);
  // A compact gantry, nozzle and bed, with a printer-family silhouette.
  if (style == 2) {
    u->drawFrame(50, 1, 28, 24); u->drawVLine(50, 24, 7); u->drawVLine(77, 24, 7);
    u->drawHLine(45, 31, 38); u->drawHLine(50, 11, 28);
    u->drawBox(61, 9, 6, 6); u->drawTriangle(61, 15, 67, 15, 64, 19);
  } else if (style == 3 || style == 4) {
    u->drawFrame(49, 1, 30, 30); u->drawLine(49, 1, 55, 6);
    u->drawLine(79, 1, 73, 6); u->drawHLine(52, 24, 24);
    u->drawHLine(52, 10, 24); u->drawBox(61, 9, 6, 5);
    u->drawTriangle(61, 14, 67, 14, 64, 18);

  } else {
    u->drawFrame(48, 1, 32, 28); u->drawHLine(48, 12, 32);
    u->drawBox(61, 10, 6, 6); u->drawTriangle(61, 16, 67, 16, 64, 20);
    u->drawHLine(54, 24, 20);
  }
  u->drawStr((128 - width) / 2, 42, name);
}

void KeystonesUI::drawSplashSelector() {
  u->clearBuffer();
  drawSplash(splashSelected);
  u->setFont(u8g2_font_5x7_tr);
  if (splashSelected < 2) {
    const char* name = SPLASH_NAMES[splashSelected];
    u->drawStr((128 - u->getStrWidth(name)) / 2, 46, name);
  }
  u->drawHLine(0, 47, 128);
  u->drawStr(0, 55, "Turn: preview");
  u->drawStr(0, 63, "Press: save Hold: back");
  flushDisplay();
}

// The ST7920 framebuffer takes roughly 150ms to transmit over software SPI.
// Avoid retransmission when pixels have not changed.
void KeystonesUI::flushDisplay() {
  const size_t size = u->getBufferTileWidth() * u->getBufferTileHeight() * 8;
  if (size != sizeof(lastFrame)) { u->sendBuffer(); return; }
  const uint8_t* pixels = u->getBufferPtr();
  if (haveFrame && memcmp(lastFrame, pixels, size) == 0) return;
  u->sendBuffer();
  ++framesSent;
  memcpy(lastFrame, pixels, size);
  haveFrame = true;
}

bool KeystonesUI::live() const {
  return ps && ps->wifiOk && ps->moonrakerOk && !ps->stale && !Network.isWifiBusy() &&
         millis()-ps->lastUpdate<=MOONRAKER_STALE_GRACE_MS;
}
uint8_t KeystonesUI::phase() const {
  if(!live())return 0;
  if(ps->state=="printing")return 3;
  if(ps->state=="paused")return 4;
  if(ps->state=="error")return 5;
  if(ps->activityState.equalsIgnoreCase("Printing"))return 2;
  if(ps->state=="standby"||ps->state=="complete"||ps->state=="cancelled")return 1;
  return 5;
}
void KeystonesUI::refreshEndpointUI(){
  const auto ep=Network.getEndpoint();
  if(ep.revision!=extrasRevision){
    extrasRevision=ep.revision;catalogLoaded=false;catalog=PrinterCatalog{};
    fileLoaded=false;metaLoaded=false;Local.loadFavorites(ep);
    if(page==PAGE_MACROS||page==PAGE_FAVORITES||page==PAGE_MACRO_ACTION||page==PAGE_FILES||page==PAGE_FILE_META||page==PAGE_CONFIRM||page==PAGE_TUNE)page=PAGE_STATUS;
  }
  if(!catalogLoaded&&Extras.copyCatalog(extrasRevision,catalog))catalogLoaded=true;
}
void KeystonesUI::homeQuick(){menu=MENU_QUICK;quickPhase=phase();stackDepth=0;selected=topIndex=0;page=PAGE_MENU;}
void KeystonesUI::openMacros(bool favorites){
  refreshEndpointUI();extraSelected=extraTop=0;if(!catalogLoaded)Extras.requestCatalog();page=favorites?PAGE_FAVORITES:PAGE_MACROS;
}
bool KeystonesUI::macroAvailable(const char* n)const{
  if(!catalogLoaded)return false;
  for(uint8_t i=0;i<catalog.count;++i)if(!strcasecmp(catalog.macros[i],n))return true;
  return false;
}
void KeystonesUI::navigateExtra(int d,int total){
  if(total<=0){extraSelected=extraTop=0;return;}
  extraSelected=(extraSelected+d+total)%total;
  if(extraSelected<extraTop)extraTop=extraSelected;
  if(extraSelected>extraTop+2)extraTop=extraSelected-2;
}
void KeystonesUI::renderRows(const char* title,const String* rows,int count,int selection,int top,const char* footer){
  u->clearBuffer();drawHeader(title);u->setFont(u8g2_font_6x12_tr);
  for(int i=0;i<3&&top+i<count;++i){int y=24+i*14;
    if(top+i==selection){u->drawBox(0,y-11,128,13);u->setDrawColor(0);u->drawStr(2,y,">");}
    u->drawStr(12,y,clip(rows[i],19).c_str());u->setDrawColor(1);
  }
  drawFooter(footer);flushDisplay();
}
void KeystonesUI::drawMacroList(){
  if(!catalogLoaded&&Extras.copyCatalog(extrasRevision,catalog))catalogLoaded=true;
  const bool fav=page==PAGE_FAVORITES;int n=fav?Local.favorites.count:catalog.count;
  if(extraSelected>n)extraSelected=extraTop=0;
  String rows[3];for(int i=0;i<3&&extraTop+i<=n;i++){
    int idx=extraTop+i;
    if(idx==n)rows[i]=fav?"+ Find macros":"Refresh list";
    else{const char* m=fav?Local.favorites.names[idx]:catalog.macros[idx];rows[i]=String(Local.isFavorite(m)?"* ":"")+m;}
  }
  const char* foot=!catalogLoaded&&!fav?"Finding macros...":(!fav&&catalog.truncated?"List limited":"Press=options Hold=back");
  renderRows(fav?"FAVORITES":"MACROS",rows,n+1,extraSelected,extraTop,foot);
}
void KeystonesUI::drawMacroActions(){
  String rows[3]={"Run",Local.isFavorite(selectedMacro.c_str())?"Remove favorite":"Pin favorite","Back"};
  renderRows("MACRO",rows,3,macroAction,0,clip(selectedMacro,25).c_str());
}
void KeystonesUI::openFiles(const String& dir){
  refreshEndpointUI();folder=dir;extraSelected=extraTop=0;fileLoaded=false;
  fileRequestId=Extras.requestDirectory(extrasRevision,folder);requestStarted=millis();page=PAGE_FILES;
}
void KeystonesUI::drawFileList(){
  if(!fileLoaded&&Extras.copyDirectory(extrasRevision,fileRequestId,directory)){fileLoaded=true;extraSelected=extraTop=0;}
  int n=fileLoaded&&directory.ok?directory.count:0;String rows[3];
  for(int i=0;i<3&&extraTop+i<=n;i++){
    int idx=extraTop+i;
    if(idx==0)rows[i]=folder.length()?"[..] Parent":(fileLoaded&&directory.ok?"Back":"Retry / Back");
    else{const auto& e=directory.entries[idx-1];rows[i]=String(e.directory?"[+] ":"")+e.name;}
  }
  const char* foot=!fileLoaded?(millis()-requestStarted>8000?"Waiting - press retry":"Loading files..."):(!directory.ok?directory.error:(directory.truncated?"List limited":"Select file/folder"));
  renderRows("FILES",rows,n+1,extraSelected,extraTop,foot);
}
void KeystonesUI::drawFileMeta(){
  if(!metaLoaded&&Extras.copyMetadata(extrasRevision,metaRequestId,fileMeta))metaLoaded=true;
  u->clearBuffer();drawHeader("FILE");u->setFont(u8g2_font_5x7_tr);
  String name=chosenFile.substring(chosenFile.lastIndexOf('/')+1);u->drawStr(1,23,clip(name,25).c_str());char buf[32];
  if(metaLoaded&&fileMeta.ok){
    if(fileMeta.seconds)snprintf(buf,sizeof(buf),"ETA %luh %lum",(unsigned long)fileMeta.seconds/3600,(unsigned long)(fileMeta.seconds/60)%60);
    else snprintf(buf,sizeof(buf),"ETA unknown");
    u->drawStr(1,35,buf);
    if(fileMeta.filamentGrams>0){snprintf(buf,sizeof(buf),"Filament %.1fg",fileMeta.filamentGrams);u->drawStr(1,46,buf);}
    else u->drawStr(1,46,"Ready to select");
  }else u->drawStr(1,35,metaLoaded?fileMeta.error:"Metadata loading");
  drawFooter(phase()==1?"Press=start Hold=back":"Printer not idle");flushDisplay();
}
void KeystonesUI::openProfiles(){refreshEndpointUI();extraSelected=extraTop=0;page=PAGE_PROFILES;}
void KeystonesUI::drawProfiles(){
  const auto ep=Network.getEndpoint();String rows[3];int n=Local.profileCount;
  for(int i=0;i<3&&extraTop+i<n+3;i++){int idx=extraTop+i;
    if(idx<n){const auto& pr=Local.profiles[idx];rows[i]=String(ep.host==pr.host&&ep.port==pr.port?"* ":"")+pr.host+":"+String(pr.port);}
    else if(idx==n)rows[i]="+ Find printers";else if(idx==n+1)rows[i]="+ Save current";else rows[i]="Back";
  }
  renderRows("PRINTERS",rows,n+3,extraSelected,extraTop,"Press=switch Hold=back");
}
void KeystonesUI::openTune(uint8_t kind){
  if(phase()!=3&&phase()!=4){setNotice("No active print");return;}
  if(kind==2&&!ps->fanPresent){setNotice("No part fan");return;}
  tuneKind=kind;tuneStep=5;
  if(kind==0){tuneValue=(int)ps->speedFactor;tuneMin=10;tuneMax=200;}
  else if(kind==1){tuneValue=(int)ps->flowFactor;tuneMin=50;tuneMax=150;}
  else if(kind==2){tuneValue=(int)ps->fanPercent;tuneMin=0;tuneMax=100;}
  else{tuneValue=0;tuneMin=-5;tuneMax=5;tuneStep=1;}
  tuneValue=constrain(tuneValue,tuneMin,tuneMax);page=PAGE_TUNE;
}
void KeystonesUI::drawTuneValue(){
  const char* names[]={"PRINT SPEED","FLOW","PART FAN","Z CHANGE"};
  u->clearBuffer();drawHeader(names[tuneKind]);u->setFont(u8g2_font_7x14B_tr);
  char b[24];if(tuneKind<3)snprintf(b,sizeof(b),"%d%%",tuneValue);else snprintf(b,sizeof(b),"%+.2f mm",tuneValue*.02);
  u->drawStr((128-u->getStrWidth(b))/2,33,b);u->setFont(u8g2_font_5x7_tr);u->drawStr(1,47,tuneKind<3?"Turn to adjust":"Incremental; check gap");
  drawFooter("Press=apply Hold=back");flushDisplay();
}
void KeystonesUI::requestConfirmation(const String& title,const String& command,uint8_t kind,uint8_t guard){
  confirmReturn=page;confirmTitle=title;confirmCommand=command;confirmKind=kind;confirmGuard=guard;
  confirmRevision=Network.getEndpoint().revision;confirmYes=false;page=PAGE_CONFIRM;
}
void KeystonesUI::drawConfirm(){
  u->clearBuffer();drawHeader("CONFIRM");u->setFont(u8g2_font_6x12_tr);u->drawStr(1,24,clip(confirmTitle,21).c_str());u->setFont(u8g2_font_5x7_tr);
  String detail=confirmKind==4?wifiSelectedSSID:confirmKind==2?confirmCommand.substring(confirmCommand.lastIndexOf('/')+1):Network.getMoonrakerHost()+":"+String(Network.getMoonrakerPort());
  u->drawStr(1,34,clip(detail,25).c_str());u->setFont(u8g2_font_6x12_tr);
  u->drawBox(confirmYes?69:8,38,51,14);u->setDrawColor(confirmYes?1:0);u->drawStr(22,49,"NO");u->setDrawColor(confirmYes?0:1);u->drawStr(82,49,"YES");u->setDrawColor(1);
  drawFooter("Turn to Yes, press");flushDisplay();
}
void KeystonesUI::runConfirmation(){
  page=confirmReturn;
  if(confirmRevision!=Network.getEndpoint().revision){setNotice("Printer changed");return;}
  if(confirmKind==3){Network.resetWiFiAndSettings();setNotice("Reset requested");return;}
  if(confirmKind==4){
    if(ps->state=="printing"||ps->state=="paused"||ps->activityState.equalsIgnoreCase("Printing")){clearWifiPassword();page=PAGE_WIFI_SCAN;setNotice("Wait for idle");return;}
    bool ok=Network.requestWifiConnect(wifiSelectedSSID,wifiPassword);clearWifiPassword();
    if(ok)page=PAGE_WIFI_CONNECT;else{page=PAGE_WIFI_SCAN;setNotice("WiFi busy");}
    return;
  }
  if(!live()||(confirmGuard==1&&phase()!=1)||(confirmGuard==2&&phase()!=3&&phase()!=4)){setNotice("Printer state changed");return;}
  bool ok=confirmKind==2?Moonraker.startFile(confirmCommand):Moonraker.sendGcode(confirmCommand,confirmGuard);
  setNotice(ok?"Queued":"Not sent");
  if(ok){page=PAGE_STATUS;menu=MENU_MAIN;stackDepth=0;selected=topIndex=0;}
}

void KeystonesUI::debugState() const{
  Serial.printf("UI page=%d menu=%d selected=%d extra=%d catalog=%d macros=%u files=%u profiles=%u favorites=%u\n",
    (int)page,(int)menu,selected,extraSelected,catalogLoaded,catalog.count,fileLoaded?directory.count:0,Local.profileCount,Local.favorites.count);
}

void KeystonesUI::clearWifiPassword(){
  volatile char* q=wifiPassword;for(size_t i=0;i<sizeof(wifiPassword);i++)q[i]=0;
  wifiPasswordLen=0;wifiGroup=wifiChar=0;
}
const char* KeystonesUI::wifiCharset() const {
  static const char* groups[]={"abcdefghijklmnopqrstuvwxyz","ABCDEFGHIJKLMNOPQRSTUVWXYZ","0123456789"," !\"#$%&'()*+,-./:;<=>?@[\\]^_\x60{|}~"};
  return groups[wifiGroup<4?wifiGroup:0];
}
void KeystonesUI::openWifiScan(){
  if(ps->state=="printing"||ps->state=="paused"||ps->activityState.equalsIgnoreCase("Printing")){setNotice("Wait for idle");return;}
  if(!Network.requestWifiScan()){setNotice("WiFi busy");return;}
  wifiListLoaded=false;extraSelected=extraTop=0;clearWifiPassword();page=PAGE_WIFI_SCAN;
}
void KeystonesUI::drawWifiNetworks(){
  if(!wifiListLoaded&&Network.copyWifiScan(wifiResults)){wifiListLoaded=true;extraSelected=extraTop=0;}
  int n=wifiListLoaded&&wifiResults.ok?wifiResults.count:0;String rows[3];String connected=WiFi.SSID();
  for(int i=0;i<3&&extraTop+i<=n;i++){
    int idx=extraTop+i;if(idx==0)rows[i]=wifiListLoaded?"Scan again":"Scanning...";
    else{auto& ap=wifiResults.aps[idx-1];rows[i]=String(connected==ap.ssid?"*":"")+String(ap.rssi)+" "+ap.ssid;}
  }
  const char* footer=!wifiListLoaded?"Scanning 2.4GHz":!wifiResults.ok?"Scan failed - retry":wifiResults.truncated?"Strongest networks":"RSSI + SSID; * current";
  renderRows("WIFI",rows,n+1,extraSelected,extraTop,footer);
}
void KeystonesUI::chooseWifi(){
  if(!wifiListLoaded||!wifiResults.ok||extraSelected<1||extraSelected>wifiResults.count)return;
  auto& ap=wifiResults.aps[extraSelected-1];wifiAuth=ap.auth;wifiSelectedSSID=ap.ssid;
  if(wifiSelectedSSID==WiFi.SSID()&&WiFi.status()==WL_CONNECTED){setNotice("Already connected");return;}
  if(wifiAuth!=WIFI_AUTH_OPEN&&wifiAuth!=WIFI_AUTH_WPA_PSK&&wifiAuth!=WIFI_AUTH_WPA2_PSK&&wifiAuth!=WIFI_AUTH_WPA_WPA2_PSK&&wifiAuth!=WIFI_AUTH_WPA3_PSK&&wifiAuth!=WIFI_AUTH_WPA2_WPA3_PSK){setNotice("Unsupported auth");return;}
  clearWifiPassword();wifiAction=2;
  if(wifiAuth==WIFI_AUTH_OPEN)requestConfirmation("Join OPEN WiFi?","",4,0);else page=PAGE_WIFI_PASS;
}
void KeystonesUI::drawWifiPassword(){
  u->clearBuffer();drawHeader("WI-FI PASS");u->setFont(u8g2_font_5x7_tr);u->drawStr(1,21,clip(wifiSelectedSSID,25).c_str());
  char mask[19];uint8_t n=min((uint8_t)16,wifiPasswordLen);memset(mask,'*',n);mask[n]=0;
  char b[32];snprintf(b,sizeof(b),"%u chars %s",wifiPasswordLen,mask);u->drawStr(1,31,clip(b,25).c_str());
  const char* group[]={"abc","ABC","123","SYM"};snprintf(b,sizeof(b),"%s  [%c]",group[wifiGroup],wifiCharset()[wifiChar]);u->setFont(u8g2_font_7x14B_tr);u->drawStr((128-u->getStrWidth(b))/2,48,b);
  drawFooter("Click:add 2x:group Hold");flushDisplay();
}
void KeystonesUI::drawWifiActions(){
  const String all[]={"Join WiFi","Delete last","Keep editing","Cancel"};int top=wifiAction>2?1:0;String rows[3];for(int i=0;i<3&&top+i<4;i++)rows[i]=all[top+i];
  renderRows("PASSWORD",rows,4,wifiAction,top,"Hold=edit");
}
void KeystonesUI::drawWifiConnect(){
  u->clearBuffer();drawHeader("WIFI");u->setFont(u8g2_font_6x12_tr);u->drawStr(1,23,clip(wifiSelectedSSID,21).c_str());
  if(Network.wifiConnectBusy()){u->drawStr(1,37,"Connecting...");u->setFont(u8g2_font_5x7_tr);u->drawStr(1,47,"Trying without saving");}
  else if(Network.wifiConnectResult()==1){u->drawStr(1,37,"Connected + saved");u->setFont(u8g2_font_5x7_tr);u->drawStr(1,47,Network.localIP().c_str());}
  else{u->drawStr(1,37,"Join failed");u->setFont(u8g2_font_5x7_tr);u->drawStr(1,47,"Restored old settings");}
  drawFooter(Network.wifiConnectBusy()?"Please wait":"Press=back");flushDisplay();
}
void KeystonesUI::drawWifiStatus(){
  u->clearBuffer();drawHeader("WIFI INFO");u->setFont(u8g2_font_5x7_tr);
  String ssid=WiFi.SSID();u->drawStr(1,22,clip(ssid.length()?ssid:"Not connected",25).c_str());
  char b[32];snprintf(b,sizeof(b),"RSSI %lddBm Ch%ld",(long)WiFi.RSSI(),(long)WiFi.channel());u->drawStr(1,34,b);
  u->drawStr(1,46,Network.localIP().c_str());drawFooter("Press=back");flushDisplay();
}
