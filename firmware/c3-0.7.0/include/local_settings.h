#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "extras.h"

constexpr uint8_t KS_MAX_FAVORITES=8;
constexpr uint8_t KS_MAX_PROFILES=6;
struct StoredFavorites {
  char host[20]{}; uint16_t port=0; uint8_t count=0;
  char names[KS_MAX_FAVORITES][KS_MACRO_LEN]{};
};
struct SavedPrinter {
  char host[20]{}; uint16_t port=0;char name[24]{};
};
class LocalSettings {
public:
  StoredFavorites favorites;
  SavedPrinter profiles[KS_MAX_PROFILES]{};
  uint8_t profileCount=0;
  void begin();
  void loadFavorites(const MoonrakerEndpoint& ep);
  bool isFavorite(const char* n)const;
  bool toggleFavorite(const char* n);
  bool remember(const MoonrakerEndpoint& ep,const char* name);
private:
  String favoriteKey;
  void saveFavorites();
  void saveProfiles();
};
extern LocalSettings Local;
