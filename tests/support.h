#pragma once
#include <string>
#include <map>
#include <vector>
#include <deque>
#include <cassert>
#include <cstring>
#include <iostream>
#include <type_traits>
#include <cmath>
#include "RainLogic.h"
#include "RainProtocol.h"
struct String:std::string {
  using std::string::string;using std::string::operator=;
  String(const std::string &s):std::string(s){}
  template<class T,typename std::enable_if<std::is_arithmetic<T>::value,int>::type=0>
  String(T v):std::string(std::to_string(v)){}
};
inline uint64_t clockMs=100;
inline uint64_t uptimeMs(){return clockMs;}
inline uint64_t rtcTimeMs(){return clockMs;}
inline String u64(uint64_t n){return String(n);}
inline uint32_t esp_random(){static uint32_t n=1000;return ++n;}
inline uint64_t random64(){return esp_random();}
inline int pins[49]{};
constexpr int HIGH=1,LOW=0,RADIOLIB_ERR_NONE=0;
inline void digitalWrite(int pin,int value){pins[pin]=value;}
inline int digitalRead(int pin){return pins[pin];}
inline void delay(int){}
using SemaphoreHandle_t=void*;
constexpr int portMAX_DELAY=0;
inline void xSemaphoreTake(void*,int){}
inline void xSemaphoreGive(void*){}
#define RTC_DATA_ATTR
#define IRAM_ATTR
#define constrain(x,a,b) ((x)<(a)?(a):((x)>(b)?(b):(x)))
template<class T> T min(T a,T b){return a<b?a:b;}
inline size_t strlcpy(char *out,const char *in,size_t size){size_t n=strlen(in);if(size){strncpy(out,in,size-1);out[size-1]=0;}return n;}
struct Device {uint32_t getFreeHeap(){return 100000;}};
struct Printer {template<class...T> void printf(const char *,T...){};void println(const char *){}};
inline Printer Serial;
struct Radio {float getRSSI(){return -85;}float getSNR(){return 9;}int startReceive(){return 0;}uint32_t getTimeOnAir(size_t n){return 40000+n*1200;}};
inline std::map<std::string,std::vector<uint8_t>> nvs;
inline bool failWrite=false;
struct MemoryPreferences {
  std::string prefix,space;
  explicit MemoryPreferences(std::string p="storage"):prefix(p){}
  bool begin(const char *s,bool){space=prefix+"/"+s+"/";return true;}
  void end(){}
  size_t putBytes(const char *key,const void *data,size_t n){if(failWrite)return 0;auto p=(const uint8_t*)data;nvs[space+key]={p,p+n};return n;}
  size_t getBytes(const char *key,void *data,size_t n){auto it=nvs.find(space+key);if(it==nvs.end())return 0;size_t len=it->second.size();if(len>n)return 0;memcpy(data,it->second.data(),len);return len;}
  template<class T>T get(const char *k,T fallback){T value;return getBytes(k,&value,sizeof(value))==sizeof(value)?value:fallback;}
  template<class T>size_t put(const char *k,T v){return putBytes(k,&v,sizeof(v));}
  uint8_t getUChar(const char *k,uint8_t v=0){return get(k,v);}size_t putUChar(const char*k,uint8_t v){return put(k,v);}
  uint16_t getUShort(const char*k,uint16_t v=0){return get(k,v);}
  uint32_t getUInt(const char*k,uint32_t v=0){return get(k,v);}size_t putUInt(const char*k,uint32_t v){return put(k,v);}
  uint64_t getULong64(const char*k,uint64_t v=0){return get(k,v);}size_t putULong64(const char*k,uint64_t v){return put(k,v);}
  bool getBool(const char*k,bool v=false){return get(k,v);}size_t putBool(const char*k,bool v){return put(k,v);}
};
inline std::map<std::string,std::string> files;
inline bool fsMounted=false,fsFormatted=false,fsFailOpen=false,fsFailWrite=false;
struct File {
  std::string *data=nullptr;size_t position=0;
  explicit operator bool() const{return data!=nullptr;}
  void close(){data=nullptr;}
  size_t size(){return data?data->size():0;}
  size_t print(const String &s){if(!data||fsFailWrite)return 0;data->append(s);return s.size();}
  bool available(){return data&&position<data->size();}
  char read(){return (*data)[position++];}
};
struct MemoryFS {
  bool begin(bool=false,const char * ="/littlefs",int=10,const char * ="spiffs"){fsMounted=fsFormatted;return fsMounted;}
  void end(){fsMounted=false;}
  bool exists(const char *p){return files.count(p);}
  bool remove(const char *p){return files.erase(p)>0;}
  File open(const char *p,const char *mode){
    if(!fsMounted||fsFailOpen||(mode[0]=='r'&&!files.count(p)))return {};
    if(mode[0]=='w')files[p].clear();return File{&files[p],0};
  }
};
bool emit(bool tx,RainFrame &f);
