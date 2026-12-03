#include "support.h"
using Preferences=MemoryPreferences;
MemoryFS LittleFS;
bool coreLogReady=false,coreUtcAvailable=false;
String coreLogError,coreRole="TX";
int64_t coreUtcOffsetMs=0;
uint32_t coreLogFailures=0;
uint8_t coreLogSlot=0;
constexpr size_t CORE_LOG_SEGMENT_LIMIT=16384;
constexpr int ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_SUBTYPE_ANY=255,ESP_OK=0,CONTENT_LENGTH_UNKNOWN=-1;
using esp_err_t=int;
bool partitionPresent=true;int formatError=0;
void *esp_partition_find_first(int,int,const char *){return partitionPresent?(void*)1:nullptr;}
int esp_littlefs_format(const char *){if(formatError)return formatError;files.clear();fsFormatted=true;return ESP_OK;}
const char *esp_err_to_name(int){return "FLASH_ERROR";}
void beforeStorageFormat(){}
bool coreIsAuthenticated(){return true;}
struct Web {
  String body;int status=0;
  void sendHeader(const char *,const String &){}
  void setContentLength(int){}
  void send(int code,const char *,const String &value){status=code;body=value;}
  void sendContent(const String &value){body+=value;}
} web;
#include "storage_functions.h"
int main(){
  for(const char *role:{"TX","RX"}){
    coreRole=role;coreLogReady=false;fsFormatted=false;coreInitLog();assert(!coreLogReady&&!coreLogError.empty());
    assert(corePrepareLog());assert(coreLogReady);
    coreUtcAvailable=true;coreUtcOffsetMs=1796292000000LL-(int64_t)clockMs;
    for(int i=0;i<2000;++i){clockMs+=10;coreLogEvent("relay_coil_change",i);}
    assert(coreLogBytes()<=2*CORE_LOG_SEGMENT_LIMIT);
    assert(files.count("/diag0.csv")&&files.count("/diag1.csv"));
    downloadLogs();assert(web.status==200);
    assert(web.body.rfind("timestamp_utc_ms,uptime_ms,role,event,value\n",0)==0);
    assert(web.body.find("relay_coil_change,1999\n")!=std::string::npos);
    assert(web.body.find("relay_coil_change,0\n")==std::string::npos);
    uint8_t slot=coreLogSlot;coreLogReady=false;coreInitLog();assert(coreLogSlot==slot);
    fsFailOpen=true;auto errors=coreLogFailures;coreLogEvent("error");assert(coreLogFailures==errors+1&&!coreLogError.empty());fsFailOpen=false;
    fsFailWrite=true;errors=coreLogFailures;coreLogEvent("error");assert(coreLogFailures==errors+1);fsFailWrite=false;
    assert(corePrepareLog());assert(coreLogBytes()==0&&coreLogError.empty());
  }
  partitionPresent=false;assert(!corePrepareLog());assert(coreLogError.find("particion")!=std::string::npos);partitionPresent=true;
  formatError=5;assert(!corePrepareLog());assert(coreLogError.find("FLASH_ERROR")!=std::string::npos);formatError=0;assert(corePrepareLog());
  std::cout<<"Actual storage functions: both roles, mount failures, format, circular rotation, UTC/monotonic CSV, download and recovery passed\n";
}
