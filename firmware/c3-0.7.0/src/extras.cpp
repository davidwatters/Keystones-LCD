#include "extras.h"
#include "config.h"
#include "bounded_response.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <memory>
#include <cstring>
#include <cctype>

KeystonesExtras Extras;

namespace {
String encodePath(const String& path) {
  String encoded;
  encoded.reserve(path.length()*3);
  const char* hex="0123456789ABCDEF";
  for (size_t i=0;i<path.length();++i) {
    uint8_t b=path[i];
    if ((b>='a'&&b<='z')||(b>='A'&&b<='Z')||(b>='0'&&b<='9')||b=='-'||b=='_'||b=='.'||b=='~')
      encoded+=(char)b;
    else { encoded+='%'; encoded+=hex[b>>4]; encoded+=hex[b&15]; }
  }
  return encoded;
}
bool readJson(const MoonrakerEndpoint& ep,const String& path,JsonDocument& doc,size_t maxBytes,char* error=nullptr,size_t errorLen=0) {
  auto err=[&](const char* msg){if(error&&errorLen)snprintf(error,errorLen,"%s",msg);};
  if (!Network.isWifiConnected() || Network.isPortalActive() || ep.host=="0.0.0.0"){err("WiFi/portal unavailable");return false;}
  HTTPClient http;
  http.setConnectTimeout(MOONRAKER_CONNECT_TIMEOUT_MS);
  http.setTimeout(MOONRAKER_HTTP_TIMEOUT_MS);
  if (!http.begin("http://"+ep.host+":"+String(ep.port)+path)){err("Invalid endpoint");return false;}
  int code=http.GET();
  if(code!=200){if(error&&errorLen)snprintf(error,errorLen,"HTTP %d",code);http.end();return false;}
  String body;
  bool ok=readBoundedResponse(http,body,maxBytes);
  http.end();
  if(!ok){err("Incomplete/large reply");return false;}
  auto jsonErr=deserializeJson(doc,body);if(jsonErr){err(jsonErr.c_str());return false;}
  if(doc["result"].isNull()){err("Missing result");return false;}return true;
}
bool validMacro(const char* name) {
  if (!name || !*name || name[0]=='_' || strlen(name)>=KS_MACRO_LEN) return false;
  for (const char* q=name;*q;++q)
    if (!(isalnum((unsigned char)*q)||*q=='_')) return false;
  return true;
}
bool validComponent(const char* n) {
  if (!n || !*n || strlen(n)>=KS_NAME_LEN || !strcmp(n,".") || !strcmp(n,"..")) return false;
  for (const char* q=n;*q;++q) if (*q=='/'||*q=='\\'||(unsigned char)*q<32) return false;
  return true;
}
}
void KeystonesExtras::begin() { mutex=xSemaphoreCreateMutex(); }
void KeystonesExtras::clearForEndpoint(uint32_t rev) {
  if (!mutex||xSemaphoreTake(mutex,portMAX_DELAY)!=pdTRUE) return;
  catalog=PrinterCatalog{}; catalog.revision=rev;
  directory.revision=0; directory.id=0;
  metadata=MetadataReply{}; request=Request{};
  wantCatalog=true; catalogRetryAt=0;
  xSemaphoreGive(mutex);
}
void KeystonesExtras::requestCatalog() {
  if (!mutex||xSemaphoreTake(mutex,portMAX_DELAY)!=pdTRUE) return;
  wantCatalog=true; catalogRetryAt=0;catalog.ready=false;
  xSemaphoreGive(mutex);
}
bool KeystonesExtras::copyCatalog(uint32_t rev, PrinterCatalog& out) {
  if (!mutex||xSemaphoreTake(mutex,0)!=pdTRUE) return false;
  bool ok=catalog.revision==rev && catalog.ready;
  if(ok) out=catalog;
  xSemaphoreGive(mutex);
  return ok;
}
uint32_t KeystonesExtras::requestPath(uint32_t rev,uint8_t type,const String& path) {
  if (!mutex||path.length()>KS_PATH_LEN||xSemaphoreTake(mutex,portMAX_DELAY)!=pdTRUE) return 0;
  request.id=++nextId; if(!request.id) request.id=++nextId;
  request.revision=rev; request.type=type;request.attempt=0;request.notBefore=0;
  path.toCharArray(request.path,sizeof(request.path));
  const uint32_t id=request.id;
  xSemaphoreGive(mutex); return id;
}
uint32_t KeystonesExtras::requestDirectory(uint32_t rev,const String& path) { return requestPath(rev,1,path); }
uint32_t KeystonesExtras::requestMetadata(uint32_t rev,const String& path) { return requestPath(rev,2,path); }
bool KeystonesExtras::copyDirectory(uint32_t rev,uint32_t id,DirectoryReply& out) {
  if (!mutex||xSemaphoreTake(mutex,0)!=pdTRUE) return false;
  bool ok=directory.id==id && directory.revision==rev;
  if(ok) out=directory;
  xSemaphoreGive(mutex);return ok;
}
bool KeystonesExtras::copyMetadata(uint32_t rev,uint32_t id,MetadataReply& out) {
  if (!mutex||xSemaphoreTake(mutex,0)!=pdTRUE) return false;
  bool ok=metadata.id==id && metadata.revision==rev;
  if(ok) out=metadata;
  xSemaphoreGive(mutex);return ok;
}
bool KeystonesExtras::fetchCatalog(const MoonrakerEndpoint& ep,PrinterCatalog& c) {
  JsonDocument doc;
  if(!readJson(ep,"/printer/objects/list",doc,12288)) return false;
  JsonArray objects=doc["result"]["objects"];
  if(objects.isNull()) return false;
  for(const char* n:objects) {
    if(!n)continue;
    if(!strcmp(n,"heater_bed"))c.hasBed=true;
    if(!strcmp(n,"fan"))c.hasFan=true;
    if(!strcmp(n,"pause_resume"))c.hasPause=true;
    if(!strcmp(n,"bed_mesh"))c.hasMesh=true;
    if(strncmp(n,"gcode_macro ",12))continue;
    const char* name=n+12;
    if(!validMacro(name))continue;
    if(c.count>=KS_MAX_MACROS){c.truncated=true;continue;}
    snprintf(c.macros[c.count++],KS_MACRO_LEN,"%s",name);
  }
  // Stable alphabetic order for the knob UI; don't sort on the render task.
  for(uint8_t i=1;i<c.count;++i){
    char value[KS_MACRO_LEN];memcpy(value,c.macros[i],sizeof(value));
    int j=i-1;while(j>=0 && strcasecmp(c.macros[j],value)>0){memcpy(c.macros[j+1],c.macros[j],sizeof(value));--j;}
    memcpy(c.macros[j+1],value,sizeof(value));
  }
  c.ready=true;c.revision=ep.revision;return true;
}
void KeystonesExtras::fetchDirectory(const MoonrakerEndpoint& ep,const Request& req,DirectoryReply& out) {
  out.revision=ep.revision;out.id=req.id;
  JsonDocument doc;
  String path="gcodes";
  if(req.path[0])path+="/"+String(req.path);
  if(!readJson(ep,"/server/files/directory?path="+encodePath(path),doc,24576,out.error,sizeof(out.error)))return;
  JsonVariant result=doc["result"];
  JsonArray dirs=result["dirs"], files=result["files"];
  if(dirs.isNull()||files.isNull()){snprintf(out.error,sizeof(out.error),"Bad file list");return;}
  auto add=[&](const char* name,bool isDir){
    if(!validComponent(name)){out.truncated=true;return;}
    if(!isDir){String n=name;n.toLowerCase();if(!n.endsWith(".gcode")&&!n.endsWith(".gco")&&!n.endsWith(".g"))return;}
    if(out.count>=KS_MAX_FILES){out.truncated=true;return;}
    FileEntry& e=out.entries[out.count++];e.directory=isDir;snprintf(e.name,sizeof(e.name),"%s",name);
  };
  for(JsonObject d:dirs)add(d["dirname"]|"",true);
  for(JsonObject f:files)add(f["filename"]|"",false);
  out.ok=true;
}
void KeystonesExtras::fetchMetadata(const MoonrakerEndpoint& ep,const Request& req,MetadataReply& out) {
  out.revision=ep.revision;out.id=req.id;
  JsonDocument doc;
  if(!readJson(ep,"/server/files/metadata?filename="+encodePath(String(req.path)),doc,16384,out.error,sizeof(out.error)))return;
  JsonVariant result=doc["result"];
  out.seconds=(uint32_t)max(0.0,(double)(result["estimated_time"]|0.0));
  out.filamentGrams=result["filament_weight_total"]|0.0f;
  out.ok=true;
}
void KeystonesExtras::service(const MoonrakerEndpoint& ep,bool fresh) {
  if(!mutex||!Network.isWifiConnected()||Network.isPortalActive())return;
  Request req;
  bool discover=false;
  if(xSemaphoreTake(mutex,portMAX_DELAY)==pdTRUE){
    if(request.type && (int32_t)(millis()-request.notBefore)>=0){req=request;request.type=0;}
    else if(fresh && wantCatalog && (int32_t)(millis()-catalogRetryAt)>=0){
      discover=true;wantCatalog=false;
    }
    xSemaphoreGive(mutex);
  }
  if(req.type && req.revision==ep.revision) {
    if(req.type==1){
      std::unique_ptr<DirectoryReply> result(new(std::nothrow) DirectoryReply);
      if(!result) return;
      fetchDirectory(ep,req,*result);
      if(!result->ok && retryRead(req))return;
      if(Network.getEndpoint().revision==ep.revision && xSemaphoreTake(mutex,portMAX_DELAY)==pdTRUE){
        directory=*result;xSemaphoreGive(mutex);
      }
    }else if(req.type==2){
      MetadataReply result;fetchMetadata(ep,req,result);
      if(!result.ok && retryRead(req))return;
      if(Network.getEndpoint().revision==ep.revision && xSemaphoreTake(mutex,portMAX_DELAY)==pdTRUE){
        metadata=result;xSemaphoreGive(mutex);
      }
    }
  } else if(discover) {
    std::unique_ptr<PrinterCatalog> result(new(std::nothrow) PrinterCatalog);
    bool ok=result && fetchCatalog(ep,*result);
    if(Network.getEndpoint().revision==ep.revision && xSemaphoreTake(mutex,portMAX_DELAY)==pdTRUE){
      if(ok)catalog=*result;else{wantCatalog=true;catalogRetryAt=millis()+20000;}
      xSemaphoreGive(mutex);
    }
  }
}

bool KeystonesExtras::retryRead(const Request& req){
  if(req.attempt>=2||Network.getEndpoint().revision!=req.revision)return false;
  if(xSemaphoreTake(mutex,portMAX_DELAY)!=pdTRUE)return false;
  bool ok=request.id==req.id && request.type==0;
  if(ok){request=req;request.attempt++;request.notBefore=millis()+750U*request.attempt;}
  xSemaphoreGive(mutex);
  return ok;
}
