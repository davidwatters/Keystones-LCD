#include "moonraker.h"
#include "config.h"
#include "network_manager.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "bounded_response.h"
#include "extras.h"

MoonrakerClient Moonraker;

namespace {
struct NetworkCommand {
  uint8_t type; // 1=gcode, 2=emergency stop, 3=print file
  uint8_t guard; // 0=any fresh state, 1=idle only, 2=printing/paused only
  uint32_t revision;
  uint32_t queuedAt;
  char payload[384];
};

static uint32_t nextBackoff(uint32_t current) {
  if (current < 1000) return 1000;
  if (current < 2000) return 2000;
  if (current < 5000) return 5000;
  if (current < 10000) return 10000;
  return 10000;
}
}

void MoonrakerClient::begin(PrinterState* state) {
  ps = state;
  Extras.begin();
  stateMutex = xSemaphoreCreateMutex();
  commandQueue = xQueueCreate(8, sizeof(NetworkCommand));
  resultQueue = xQueueCreate(4, 48);
  if (!stateMutex || !commandQueue || !resultQueue) { Serial.println("Moonraker init failed"); return; }
  immediatePoll.store(true);

  if (xTaskCreate(
    taskEntry,
    "moonraker",
    8192,
    this,
    1,
    &taskHandle
  ) != pdPASS) Serial.println("Moonraker task allocation failed");
}

void MoonrakerClient::taskEntry(void* arg) {
  static_cast<MoonrakerClient*>(arg)->taskLoop();
}

void MoonrakerClient::publish(const PrinterState& state) {
  if (!stateMutex) return;
  if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    pendingState = state;
    pendingReady = true;
    xSemaphoreGive(stateMutex);
  }
}

void MoonrakerClient::update() {
  if (!ps || !stateMutex) return;
  const auto e = Network.getEndpoint();
  if (ps->endpointRevision != e.revision) {
    *ps = PrinterState{};
    ps->endpointRevision = e.revision;
  }

  if (xSemaphoreTake(stateMutex, 0) == pdTRUE) {
    if (pendingReady) {
      if (pendingState.endpointRevision == e.revision) *ps = pendingState;
      pendingReady = false;
    }
    xSemaphoreGive(stateMutex);
  }
}

bool MoonrakerClient::poll() {
  immediatePoll = true;
  if (taskHandle) xTaskNotifyGive(taskHandle);
  return true;
}

bool MoonrakerClient::sendGcode(const String& script,uint8_t guard) {
  if (!taskHandle || !commandQueue || !ps || !script.length() || script.length() >= 384 || !Network.isWifiConnected() || Network.isPortalActive()) return false;
  const auto e = Network.getEndpoint();
  if (!ps->moonrakerOk || ps->stale || ps->endpointRevision != e.revision ||
      millis() - ps->lastUpdate > MOONRAKER_STALE_GRACE_MS) return false;

  NetworkCommand cmd{};
  cmd.type = 1;
  cmd.guard = guard;
  cmd.revision = e.revision;
  cmd.queuedAt = millis();
  script.substring(0, sizeof(cmd.payload) - 1).toCharArray(cmd.payload, sizeof(cmd.payload));
  return xQueueSend(commandQueue, &cmd, 0) == pdTRUE;
}

bool MoonrakerClient::startFile(const String& filename) {
  if(!taskHandle || !commandQueue || !ps || !filename.length() || filename.length()>240 ||
     !Network.isWifiConnected() || Network.isPortalActive() || !ps->moonrakerOk || ps->stale) return false;
  const auto e=Network.getEndpoint();
  if(ps->endpointRevision!=e.revision || millis()-ps->lastUpdate>MOONRAKER_STALE_GRACE_MS) return false;
  NetworkCommand cmd{};cmd.type=3;cmd.guard=1;cmd.revision=e.revision;cmd.queuedAt=millis();
  filename.toCharArray(cmd.payload,sizeof(cmd.payload));
  return xQueueSend(commandQueue,&cmd,0)==pdTRUE;
}

bool MoonrakerClient::postStartFile(const String& filename,const String& host,uint16_t port) {
  HTTPClient http;
  http.setConnectTimeout(MOONRAKER_CONNECT_TIMEOUT_MS);http.setTimeout(MOONRAKER_GCODE_TIMEOUT_MS);
  if(!http.begin("http://"+host+":"+String(port)+"/printer/print/start"))return false;
  http.addHeader("Content-Type","application/json");
  JsonDocument doc;doc["filename"]=filename;String body;serializeJson(doc,body);
  int code=http.POST(body);http.end();return code>=200 && code<300;
}

bool MoonrakerClient::emergencyStop() {
  if (!taskHandle || !commandQueue || !Network.isWifiConnected() || Network.isPortalActive()) return false;
  const auto e = Network.getEndpoint();
  if (e.host == "0.0.0.0") return false;
  NetworkCommand cmd{};
  cmd.type = 2;
  cmd.revision = e.revision;
  cmd.queuedAt = millis();
  xQueueReset(commandQueue);
  return xQueueSendToFront(commandQueue, &cmd, 0) == pdTRUE;
}

bool MoonrakerClient::fetchSnapshot(PrinterState& out, const String& host, uint16_t port) {
  out.wifiOk = WiFi.status() == WL_CONNECTED;
  if (!out.wifiOk) {
    out.moonrakerOk = false;
    out.error = "WiFi lost";
    out.state = "offline";
    return false;
  }

  HTTPClient http;
  String url = String("http://") + host + ":" + String(port) +
    "/printer/objects/query?extruder&heater_bed&print_stats&display_status&virtual_sdcard&gcode_move&toolhead&fan&idle_timeout";

  // This runs in a background FreeRTOS task, so a failed connection cannot stall the UI.
  http.setConnectTimeout(MOONRAKER_CONNECT_TIMEOUT_MS);
  http.setTimeout(MOONRAKER_HTTP_TIMEOUT_MS);
  if (host == "0.0.0.0" || Network.isPortalActive() || !http.begin(url)) { out.state = "offline"; out.error = "No printer"; return false; }
  int code = http.GET();

  if (code != 200) {
    out.moonrakerOk = false;
    out.error = "Moonraker " + host + ":" + String(port) + " HTTP " + String(code);
    out.state = "offline";
    http.end();
    return false;
  }

  String payload;
  const bool received = readBoundedResponse(http, payload, MOONRAKER_MAX_JSON_BYTES);
  http.end();
  if (!received) {
    out.error = "Response invalid"; out.state = "error"; return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    out.moonrakerOk = false;
    out.error = String("JSON ") + err.c_str();
    out.state = "error";
    return false;
  }

  JsonObject st = doc["result"]["status"];
  if (st.isNull() || st["print_stats"].isNull() || st["extruder"].isNull()) {
    out.error = "Invalid status"; out.state = "error"; return false;
  }
  out.hotendTemp = st["extruder"]["temperature"] | 0.0;
  out.hotendTarget = st["extruder"]["target"] | 0.0;
  out.bedTemp = st["heater_bed"]["temperature"] | 0.0;
  out.bedTarget = st["heater_bed"]["target"] | 0.0;
  out.progress = constrain((int)((st["display_status"]["progress"] | 0.0) * 100.0), 0, 100);
  out.message = String((const char*)(st["display_status"]["message"] | "")).substring(0, 128);
  out.activityState = String((const char*)(st["idle_timeout"]["state"] | "Idle"));
  out.state = String((const char*)(st["print_stats"]["state"] | "unknown"));
  out.file = String((const char*)(st["print_stats"]["filename"] | "")).substring(0, 255);
  out.x = st["gcode_move"]["gcode_position"][0] | 0.0;
  out.y = st["gcode_move"]["gcode_position"][1] | 0.0;
  out.z = st["gcode_move"]["gcode_position"][2] | 0.0;
  out.speedFactor = (st["gcode_move"]["speed_factor"] | 1.0) * 100.0;
  out.fanPercent = (st["fan"]["speed"] | 0.0) * 100.0;
  out.flowFactor = (st["gcode_move"]["extrude_factor"] | 1.0) * 100.0;
  out.bedPresent = !st["heater_bed"].isNull(); out.fanPresent = !st["fan"].isNull();
  out.printSeconds = st["print_stats"]["print_duration"] | 0U;
  out.currentLayer = st["print_stats"]["info"]["current_layer"] | 0;
  out.totalLayers = st["print_stats"]["info"]["total_layer"] | 0;
  out.moonrakerOk = true;
  out.error = "";
  out.lastUpdate = millis();
  return true;
}

bool MoonrakerClient::postGcode(const String& script, const String& host, uint16_t port) {
  if (WiFi.status() != WL_CONNECTED || Network.isPortalActive()) return false;

  HTTPClient http;
  String url = String("http://") + host + ":" + String(port) + "/printer/gcode/script";
  http.setConnectTimeout(MOONRAKER_CONNECT_TIMEOUT_MS);
  http.setTimeout(MOONRAKER_GCODE_TIMEOUT_MS);
  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  JsonDocument doc;
  doc["script"] = script;
  String body;
  serializeJson(doc, body);
  int code = http.POST(body);
  http.end();
  return code >= 200 && code < 300;
}

bool MoonrakerClient::postEmergencyStop(const String& host, uint16_t port) {
  if (WiFi.status() != WL_CONNECTED || Network.isPortalActive()) return false;

  HTTPClient http;
  String url = String("http://") + host + ":" + String(port) + "/printer/emergency_stop";
  http.setConnectTimeout(MOONRAKER_CONNECT_TIMEOUT_MS);
  http.setTimeout(MOONRAKER_GCODE_TIMEOUT_MS);
  http.begin(url);
  int code = http.POST("");
  http.end();
  return code >= 200 && code < 300;
}

void MoonrakerClient::taskLoop() {
  uint32_t retryDelayMs = 1000;
  uint32_t nextPollAt = 0;
  String lastHost;
  uint16_t lastPort = 0;
  uint32_t lastRevision = 0;

  // Preserve the last valid snapshot through short Moonraker/network hiccups.
  // A macro can temporarily make an HTTP poll slow, but that does not mean
  // Moonraker is actually offline.
  PrinterState lastGoodState;
  bool haveGoodState = false;
  uint8_t consecutiveFailures = 0;
  uint32_t lastGoodAt = 0;

  for (;;) {
    NetworkCommand cmd{};
    while (commandQueue && xQueueReceive(commandQueue, &cmd, 0) == pdTRUE) {
      const auto e = Network.getEndpoint();
      if (cmd.revision != e.revision || millis() - cmd.queuedAt > MOONRAKER_COMMAND_TTL_MS ||
          !Network.isWifiConnected() || Network.isPortalActive()) {
        commandResult(cmd.type == 2 ? "ESTOP NOT SENT" : "Command expired");
        continue;
      }
      bool active=lastGoodState.state=="printing"||lastGoodState.state=="paused";
      bool idle=!active && (lastGoodState.state=="standby"||lastGoodState.state=="complete"||lastGoodState.state=="cancelled")
                    && !lastGoodState.activityState.equalsIgnoreCase("Printing");
      if(cmd.type!=2 && (cmd.guard || cmd.type==3) &&
         (!haveGoodState || lastGoodState.endpointRevision!=e.revision ||
         millis()-lastGoodAt>MOONRAKER_STALE_GRACE_MS || consecutiveFailures ||
         ((cmd.guard==1||cmd.type==3)&&!idle) || (cmd.guard==2&&!active))) {
        commandResult("Printer state changed");continue;
      }
      bool ok = cmd.type == 2 ? postEmergencyStop(e.host, e.port) :
                cmd.type == 3 ? postStartFile(String(cmd.payload),e.host,e.port) :
                                postGcode(String(cmd.payload), e.host, e.port);
      commandResult(cmd.type == 2 ? (ok ? "ESTOP acknowledged" : "ESTOP unconfirmed") :
                                    (ok ? "Command acknowledged" : "Command unconfirmed"));

      // Give Klipper/Moonraker a moment to begin processing the command before
      // requesting a new snapshot. This avoids a needless immediate timeout.
      immediatePoll = false;
      nextPollAt = millis() + 300;
    }

    const auto endpoint = Network.getEndpoint();
    const String host = endpoint.host;
    const uint16_t port = endpoint.port;

    if (endpoint.revision != lastRevision || host != lastHost || port != lastPort) {
      lastRevision = endpoint.revision;
      Extras.clearForEndpoint(endpoint.revision);
      lastHost = host;
      lastPort = port;
      retryDelayMs = 1000;
      nextPollAt = 0;
      immediatePoll = true;
      consecutiveFailures = 0;
      haveGoodState = false;
      lastGoodAt = 0;
    }

    uint32_t now = millis();
    if (immediatePoll.exchange(false) || (int32_t)(now - nextPollAt) >= 0) {

      PrinterState next;
      next.endpointRevision = endpoint.revision;
      bool ok = fetchSnapshot(next, host, port);
      if (Network.getEndpoint().revision != endpoint.revision) continue;

      if (ok) {
        consecutiveFailures = 0;
        retryDelayMs = 1000;
        lastGoodAt = millis();
        lastGoodState = next;
        haveGoodState = true;
        publish(next);
        nextPollAt = millis() + MOONRAKER_POLL_INTERVAL_MS;
      } else {
        if (consecutiveFailures < 255) consecutiveFailures++;

        const bool graceExpired = !haveGoodState ||
          (millis() - lastGoodAt >= MOONRAKER_STALE_GRACE_MS);
        const bool failureLimitReached =
          consecutiveFailures >= MOONRAKER_OFFLINE_FAILURES;

        if (!haveGoodState || (graceExpired && failureLimitReached)) {
          // Preserve the timestamp/readings for diagnosis but mark them stale/offline.
          if (haveGoodState) {
            PrinterState offline = lastGoodState;
            offline.wifiOk = next.wifiOk;
            offline.moonrakerOk = false;
            offline.stale = true;
            offline.error = next.error;
            offline.state = "offline";
            publish(offline);
          } else publish(next);
        } else if (haveGoodState) {
          // Keep displaying the last valid printer/macro state. Update Wi-Fi
          // status, but do not flash OFFLINE because of a single failed poll.
          PrinterState stale = lastGoodState;
          stale.wifiOk = WiFi.status() == WL_CONNECTED;
          stale.moonrakerOk = true;
          stale.stale = true;
          stale.error = next.error;
          publish(stale);
        }

        nextPollAt = millis() + retryDelayMs;
        retryDelayMs = nextBackoff(retryDelayMs);
      }
    }

    // Read-only catalog and file requests run in this same worker, never the UI.
    if(uxQueueMessagesWaiting(commandQueue)==0)
      Extras.service(endpoint,haveGoodState && consecutiveFailures==0 && millis()-lastGoodAt<10000);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
  }
}


void MoonrakerClient::commandResult(const char* text) {
  if (!resultQueue) return;
  char buf[48]{};
  snprintf(buf, sizeof(buf), "%s", text);
  if (xQueueSend(resultQueue, buf, 0) != pdTRUE) {
    char old[48];
    xQueueReceive(resultQueue, old, 0);
    xQueueSend(resultQueue, buf, 0);
  }
}

String MoonrakerClient::takeCommandResult() {
  char buf[48]{};
  if (resultQueue && xQueueReceive(resultQueue, buf, 0) == pdTRUE) return String(buf);
  return String();
}
