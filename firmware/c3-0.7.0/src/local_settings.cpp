#include "local_settings.h"
#include <cstring>
LocalSettings Local;
void LocalSettings::begin(){
  Preferences prefs;
  if(prefs.begin("kslocal",true)){
    if(prefs.getBytesLength("profiles")==sizeof(profiles)){
      prefs.getBytes("profiles",profiles,sizeof(profiles));
      profileCount=min((uint8_t)KS_MAX_PROFILES,prefs.getUChar("pcount",0));
      for(uint8_t i=0;i<profileCount;++i){profiles[i].host[sizeof(profiles[i].host)-1]=0;profiles[i].name[sizeof(profiles[i].name)-1]=0;}
    }
    prefs.end();
  }
}
void LocalSettings::loadFavorites(const MoonrakerEndpoint& ep){
  const String key=ep.host+":"+String(ep.port);
  uint32_t hash=2166136261U;for(size_t i=0;i<key.length();++i){hash^=(uint8_t)key[i];hash*=16777619U;}
  char k[13];snprintf(k,sizeof(k),"f%08lx",(unsigned long)hash);favoriteKey=k;
  favorites=StoredFavorites{};
  Preferences prefs;
  if(prefs.begin("kslocal",true)){
    if(prefs.getBytesLength(k)==sizeof(favorites)) prefs.getBytes(k,&favorites,sizeof(favorites));
    prefs.end();
  }
  favorites.host[sizeof(favorites.host)-1]=0;
  if(ep.host!=favorites.host||ep.port!=favorites.port||favorites.count>KS_MAX_FAVORITES)favorites=StoredFavorites{};
  ep.host.toCharArray(favorites.host,sizeof(favorites.host));favorites.port=ep.port;
  for(uint8_t i=0;i<favorites.count;++i)favorites.names[i][KS_MACRO_LEN-1]=0;
}
bool LocalSettings::isFavorite(const char* n) const{
  for(uint8_t i=0;i<favorites.count;++i)if(!strcasecmp(favorites.names[i],n))return true;return false;
}
void LocalSettings::saveFavorites(){
  Preferences prefs;if(favoriteKey.length()&&prefs.begin("kslocal",false)){
    prefs.putBytes(favoriteKey.c_str(),&favorites,sizeof(favorites));prefs.end();
  }
}
bool LocalSettings::toggleFavorite(const char* n){
  for(uint8_t i=0;i<favorites.count;++i)if(!strcasecmp(favorites.names[i],n)){
    for(uint8_t j=i;j+1<favorites.count;++j)memcpy(favorites.names[j],favorites.names[j+1],KS_MACRO_LEN);
    --favorites.count;saveFavorites();return true;
  }
  if(favorites.count>=KS_MAX_FAVORITES||strlen(n)>=KS_MACRO_LEN)return false;
  snprintf(favorites.names[favorites.count++],KS_MACRO_LEN,"%s",n);saveFavorites();return true;
}
void LocalSettings::saveProfiles(){
  Preferences prefs;if(prefs.begin("kslocal",false)){
    prefs.putBytes("profiles",profiles,sizeof(profiles));prefs.putUChar("pcount",profileCount);prefs.end();
  }
}
bool LocalSettings::remember(const MoonrakerEndpoint& ep,const char* name){
  if(ep.host=="0.0.0.0"||!ep.port)return false;
  for(uint8_t i=0;i<profileCount;++i)if(ep.host==profiles[i].host && ep.port==profiles[i].port)return true;
  if(profileCount>=KS_MAX_PROFILES)return false;
  auto& p=profiles[profileCount++];ep.host.toCharArray(p.host,sizeof(p.host));p.port=ep.port;
  snprintf(p.name,sizeof(p.name),"%s",name&&*name?name:ep.host.c_str());saveProfiles();return true;
}
