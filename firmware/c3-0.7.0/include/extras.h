#pragma once
#include <Arduino.h>
#include "network_manager.h"

constexpr uint8_t KS_MAX_MACROS = 48;
constexpr uint8_t KS_MACRO_LEN = 48;
constexpr uint8_t KS_MAX_FILES = 32;
constexpr uint8_t KS_NAME_LEN = 128;
constexpr uint8_t KS_PATH_LEN = 240;
struct PrinterCatalog {
  uint32_t revision = 0;
  bool ready = false, truncated = false;
  bool hasBed = false, hasFan = false, hasPause = false, hasMesh = false;
  uint8_t count = 0;
  char macros[KS_MAX_MACROS][KS_MACRO_LEN]{};
};
struct FileEntry {
  bool directory = false;
  char name[KS_NAME_LEN]{};
};
struct DirectoryReply {
  uint32_t revision = 0, id = 0;
  bool ok = false, truncated = false;
  uint8_t count = 0;
  char error[48]{};
  FileEntry entries[KS_MAX_FILES]{};
};
struct MetadataReply {
  uint32_t revision = 0, id = 0;
  bool ok = false;
  uint32_t seconds = 0;
  float filamentGrams = 0;
  char error[48]{};
};

class KeystonesExtras {
public:
  void begin();
  void clearForEndpoint(uint32_t rev);
  void requestCatalog();
  bool copyCatalog(uint32_t rev, PrinterCatalog& out);
  uint32_t requestDirectory(uint32_t rev, const String& path);
  uint32_t requestMetadata(uint32_t rev, const String& path);
  bool copyDirectory(uint32_t rev, uint32_t id, DirectoryReply& out);
  bool copyMetadata(uint32_t rev, uint32_t id, MetadataReply& out);
  // Only called from Moonraker worker. Never performs HTTP on the UI task.
  void service(const MoonrakerEndpoint& endpoint, bool fresh);
private:
  SemaphoreHandle_t mutex = nullptr;
  PrinterCatalog catalog;
  DirectoryReply directory;
  MetadataReply metadata;
  struct Request { uint32_t id=0, revision=0; uint8_t type=0, attempt=0; uint32_t notBefore=0; char path[KS_PATH_LEN+1]{}; };
  Request request;
  uint32_t nextId=0;
  bool wantCatalog=true;
  uint32_t catalogRetryAt=0;
  bool fetchCatalog(const MoonrakerEndpoint&, PrinterCatalog&);
  void fetchDirectory(const MoonrakerEndpoint&, const Request&, DirectoryReply&);
  void fetchMetadata(const MoonrakerEndpoint&, const Request&, MetadataReply&);
  uint32_t requestPath(uint32_t rev, uint8_t type, const String& path);
  bool retryRead(const Request& req);
};
extern KeystonesExtras Extras;
