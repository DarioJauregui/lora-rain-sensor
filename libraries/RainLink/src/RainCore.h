#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <RadioLib.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <mbedtls/md.h>
#include <mbedtls/gcm.h>
#include <mbedtls/hkdf.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_littlefs.h>
#include <esp_system.h>
#include <stddef.h>
#include <atomic>
#include <esp_timer.h>
#include <sys/time.h>
#include "RainLogic.h"
#include "Portal.h"

// Version shared by the two devices; Arduino-ESP32 core 3.3.2, RadioLib 7.8.1.
static const char *FW_VERSION = "1.3.0-prototype";
#include "RainProtocol.h"

// Runtime key loaded from NVS; public firmware binaries contain no private key.
uint8_t PAIR_KEY[32]{};
bool corePaired=false;

// Verified Heltec WiFi LoRa 32 V3 pins.
static constexpr uint8_t RADIO_NSS = 8;
static constexpr uint8_t RADIO_SCK = 9;
static constexpr uint8_t RADIO_MOSI = 10;
static constexpr uint8_t RADIO_MISO = 11;
static constexpr uint8_t RADIO_RST = 12;
static constexpr uint8_t RADIO_BUSY = 13;
static constexpr uint8_t RADIO_DIO1 = 14;
static constexpr uint8_t OLED_SDA = 17;
static constexpr uint8_t OLED_SCL = 18;
static constexpr uint8_t OLED_RST = 21;
static constexpr uint8_t VEXT_CTRL = 36;

static constexpr float LORA_FREQUENCY_MHZ = 869.525f;
static constexpr float LORA_BW_KHZ = 125.0f;
static constexpr uint8_t LORA_SF = 7;
static constexpr uint8_t LORA_CR = 5;
static constexpr int8_t LORA_POWER_DBM = 10;
static constexpr uint8_t LORA_PREAMBLE = 8;
static constexpr uint8_t LORA_SYNC_WORD = 0x12;
static constexpr float LORA_TCXO_V = 1.8f;

SX1262 radio = new Module(RADIO_NSS, RADIO_DIO1, RADIO_RST, RADIO_BUSY);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, OLED_RST, OLED_SCL, OLED_SDA);
WebServer web(80);

String coreRole;
String coreApSsid;
String coreApPassword;
String coreCsrfToken;
bool corePrototype = true;
bool coreProfileMigrated=false;
bool coreDisplayEnabled = true;
std::atomic<bool> coreMaintenance{false};
bool coreApActive = false;
uint32_t coreCloseAtMs = 0;
uint32_t coreTxCount = 0, coreTxErrors = 0, coreDutyDeferrals = 0;
uint64_t uptimeMs();
uint64_t rtcTimeMs();
String u64(uint64_t n);
uint32_t coreFrameAirtimeMs = 650;
uint32_t coreRadioRecoveries=0, coreRadioRecoveryFailures=0,coreRxRearmFailures=0;
bool coreRxRecoveryNeeded=false;
uint64_t coreLastRadioRecoveryMs=0;
bool coreLogReady=false;
String coreLogError;
uint32_t coreLogFailures=0;
bool coreUtcAvailable=false;
int64_t coreUtcOffsetMs=0;
uint8_t coreLogSlot=0;
static constexpr size_t CORE_LOG_SEGMENT_LIMIT=16384;
const char *coreLogPath(uint8_t slot){return slot?"/diag1.csv":"/diag0.csv";}
void coreInitLog(bool filesystemMounted=false){
  coreLogReady=filesystemMounted || LittleFS.begin(false,"/littlefs",10,"spiffs"); // Never format existing data.
  if(!coreLogReady){coreLogError="No se pudo montar LittleFS; inicializa el almacenamiento";return;}
  coreLogError="";
  Preferences p;if(p.begin("rainlog",true)){coreLogSlot=p.getUChar("slot",0)&1;p.end();}
}
void coreLogEvent(const char *event,int32_t value=0,uint64_t eventAt=UINT64_MAX){
  if(!coreLogReady||!event)return;
  if(!strcmp(event,"sample")||!strcmp(event,"tx")||!strcmp(event,"radio_ok"))return;
  if(eventAt==UINT64_MAX)eventAt=uptimeMs();
  uint64_t utc=coreUtcAvailable?(uint64_t)(coreUtcOffsetMs+(int64_t)eventAt):0;
  String row=(utc?u64(utc):String(""))+","+u64(eventAt)+","+coreRole+","+event+","+String(value)+"\n";
  File f=LittleFS.open(coreLogPath(coreLogSlot),"a");
  if(!f){coreLogError="No se pudo abrir el registro";++coreLogFailures;return;}
  if(f.size()+row.length()>CORE_LOG_SEGMENT_LIMIT){
    f.close();const uint8_t next=coreLogSlot^1;
    if(LittleFS.exists(coreLogPath(next))&&!LittleFS.remove(coreLogPath(next))){coreLogError="No se pudo rotar el registro";++coreLogFailures;return;}
    Preferences p;if(!p.begin("rainlog",false)){coreLogError="NVS no disponible para rotacion";++coreLogFailures;return;}
    const bool stored=p.putUChar("slot",next)==1;p.end();if(!stored){coreLogError="No se pudo guardar la rotacion";++coreLogFailures;return;}
    coreLogSlot=next;f=LittleFS.open(coreLogPath(coreLogSlot),"w");if(!f){coreLogError="No se pudo crear el segmento";++coreLogFailures;return;}
  }
  if(f.print(row)!=row.length()){coreLogError="Error de escritura LittleFS";++coreLogFailures;}f.close();
}
void beforeStorageFormat();
bool corePrepareLog(){
  beforeStorageFormat();coreLogReady=false;LittleFS.end();
  if(!esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"spiffs")){
    coreLogError="Falta la particion spiffs; OTA no modifica la tabla de particiones";++coreLogFailures;return false;
  }
  esp_err_t error=esp_littlefs_format("spiffs");
  if(error!=ESP_OK){coreLogError="LittleFS: "+String(esp_err_to_name(error));++coreLogFailures;return false;}
  coreInitLog();return coreLogReady;
}
size_t coreLogBytes(){if(!coreLogReady)return 0;size_t n=0;for(uint8_t i=0;i<2;++i){File f=LittleFS.open(coreLogPath(i),"r");if(f){n+=f.size();f.close();}}return n;}
String corePairFingerprint(){
  if(!corePaired)return "SIN CLAVE";
  uint8_t digest[32]{};
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),PAIR_KEY,sizeof(PAIR_KEY),digest);
  char out[9];snprintf(out,sizeof(out),"%02X%02X%02X%02X",digest[0],digest[1],digest[2],digest[3]);
  memset(digest,0,sizeof(digest));return String(out);
}

uint64_t uptimeMs() { return (uint64_t)esp_timer_get_time() / 1000; }
uint64_t rtcTimeMs() { timeval t; gettimeofday(&t, nullptr); return (uint64_t)t.tv_sec * 1000 + t.tv_usec / 1000; }
String u64(uint64_t n) { char b[24]; snprintf(b, sizeof(b), "%llu", (unsigned long long)n); return String(b); }
RTC_DATA_ATTR rain::Airtime coreAirtime,coreManagementAirtime;
constexpr uint32_t RADIO_BUDGET_MS=300000,MANAGEMENT_BUDGET_MS=60000;
uint32_t coreReadErrors=0,coreAuthErrors=0,coreProtocolErrors=0;
bool coreRadioReady=false;
uint64_t coreLastSentMs=0;
RainFrame coreManagementReply{};bool coreManagementReplyPending=false;
uint64_t coreManagementReplyReady=0,coreManagementReplyDeadline=0;
uint64_t managementSession();
void coreQueueManagementReply(const RainFrame &f){coreManagementReply=f;coreManagementReplyPending=true;coreManagementReplyReady=uptimeMs()+50;coreManagementReplyDeadline=uptimeMs()+60000;}
uint64_t coreDutyWaitMs() { return coreAirtime.wait(rtcTimeMs(),coreFrameAirtimeMs,RADIO_BUDGET_MS); }
void recordEvent(const char *event);
bool coreApPermanent = false;
bool coreOtaInProgress = false;
bool coreOtaAuthenticated = false;
bool coreOtaOk = false;
uint32_t coreApStartMs = 0;
uint32_t coreRebootAtMs = 0;
bool coreRoutesReady = false;
bool coreOledReady = false;
bool coreOledOn = false;
uint32_t coreScreenUntilMs = 0;
constexpr uint32_t PORTAL_WINDOW_MS = 180000;
// Implemented in each sketch.
String getStatusJson();
String roleControlsHtml();
void configureRoleRoutes();
void beforeOta();
void managementRoutes();
void managementTick();
void requestLink();
String compactTime(uint64_t ms){if(ms>=3600000)return u64(ms/3600000)+"h";if(ms>=60000)return u64(ms/60000)+"m"+u64(ms/1000%60);if(ms>=1000)return u64(ms/1000)+"s";return u64(ms)+"ms";}
int coreQuality=-1;
String coreTimer;
String stateAge(uint64_t ms){return u64(rain::stateAgeValue(ms))+rain::stateAgeUnit(ms);}
void coreSaveDevice() {
  Preferences p; p.begin("raindevice", false);
  p.putBool("prototype", corePrototype); p.putBool("display", coreDisplayEnabled); p.end();
}
void coreLoadDevice() {
  Preferences p; p.begin("raindevice", true);
  p.getBytes("key",PAIR_KEY,32); corePaired=p.getBytesLength("key")==32;
  corePrototype=p.getBool("prototype",true); coreDisplayEnabled=p.getBool("display",true); p.end();
  p.begin("raindevice",false);if(p.getUChar("simple",0)!=1){coreProfileMigrated=true;corePrototype=true;p.putBool("prototype",true);p.putUChar("simple",1);}p.end();
  struct Access {char ssid[33];char pass[64];} access{};
  p.begin("rainaccess",true);bool loaded=p.getBytes("access",&access,sizeof(access))==sizeof(access);p.end();
  if(loaded){access.ssid[32]=0;coreApSsid=access.ssid;}memset(&access,0,sizeof(access));

}
bool corePostAllowed() {
  if (coreMaintenance) { web.send(423,"text/plain","Mantenimiento activo. Reiniciar para recuperar."); return false; }
  if (!web.authenticate("admin",coreApPassword.c_str()) || web.arg("token")!=coreCsrfToken) {
    web.send(403,"text/plain","Acceso denegado"); return false;
  }
  return true;
}
bool readUnsigned(const char *key, uint64_t &n) { return rain::decimal(web.arg(key).c_str(),n); }
bool readDuration(uint64_t &n) {
  uint64_t h,m,s,ms;
  return readUnsigned("hours",h) && readUnsigned("minutes",m) && readUnsigned("seconds",s) &&
         readUnsigned("milliseconds",ms) && rain::duration(h,m,s,ms,n);
}

void signFrame(RainFrame &f) {
  uint8_t digest[32];
  memset(f.tag, 0, sizeof(f.tag));
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  mbedtls_md_hmac(md, PAIR_KEY, sizeof(PAIR_KEY),
                  reinterpret_cast<const uint8_t *>(&f),
                  offsetof(RainFrame, tag), digest);
  memcpy(f.tag, digest, sizeof(f.tag));
  memset(digest, 0, sizeof(digest));
}

bool validFrame(const RainFrame &f) {
  if (!corePaired) return false;
  if (f.magic != PROTOCOL_MAGIC || f.version != PROTOCOL_VERSION) return false;
  RainFrame check = f;
  signFrame(check);
  uint8_t diff = 0;
  for (uint8_t i = 0; i < sizeof(f.tag); i++) diff |= f.tag[i] ^ check.tag[i];
  return diff == 0;
}

RainFrame newFrame(uint8_t type, uint32_t sender, uint32_t boot,
                   uint32_t seq, uint64_t session = 0) {
  RainFrame f{};
  f.magic = PROTOCOL_MAGIC;
  f.version = PROTOCOL_VERSION;
  f.type = type;
  f.sender = sender;
  f.boot = boot;
  f.seq = seq;
  f.session = session;
  return f;
}

uint64_t random64() {
  return (static_cast<uint64_t>(esp_random()) << 32) | esp_random();
}

bool initRadio(void (*onRx)(void)) {
  SPI.begin(RADIO_SCK, RADIO_MISO, RADIO_MOSI, RADIO_NSS);
  coreRadioReady=false;
  int16_t rc = radio.begin(LORA_FREQUENCY_MHZ, LORA_BW_KHZ, LORA_SF,
                           LORA_CR, LORA_SYNC_WORD, LORA_POWER_DBM,
                           LORA_PREAMBLE, LORA_TCXO_V);
  if (rc != RADIOLIB_ERR_NONE) {
    Serial.printf("RADIO INIT ERROR %d\n", rc);
    return false;
  }
  rc = radio.setDio2AsRfSwitch(true);
  if(rc!=RADIOLIB_ERR_NONE){Serial.printf("RF SWITCH ERROR %d\n",rc);return false;}
  rc=radio.setCRC(2);if(rc!=RADIOLIB_ERR_NONE)return false;  // LoRa CRC-16, in addition to HMAC authentication.
  coreFrameAirtimeMs = (radio.getTimeOnAir(48) + 999) / 1000 + 5;
  radio.setPacketReceivedAction(onRx);
  rc = radio.startReceive();
  Serial.printf("Radio RX: %d, SF%u, %.1f MHz\n", rc, LORA_SF, LORA_FREQUENCY_MHZ);
  coreRadioReady=rc==RADIOLIB_ERR_NONE;return coreRadioReady;
}

int16_t transmitFrame(RainFrame &f,void (*onRx)(void)){
  if(!corePaired)return -32001;
  if(!coreRadioReady)return -32002;
  uint8_t wire[216];signFrame(f);size_t size=rainwire::encode(f,wire,sizeof(wire));
  if(!size)return -32003;
  const uint32_t cost=(radio.getTimeOnAir(size)+999)/1000+5;
  const uint64_t now=rtcTimeMs();const bool management=f.type==7||f.type==8;
  if(coreAirtime.wait(now,cost,RADIO_BUDGET_MS)||(management&&coreManagementAirtime.wait(now,cost,MANAGEMENT_BUDGET_MS))){++coreDutyDeferrals;return -32000;}
  coreAirtime.spend(now,cost,RADIO_BUDGET_MS);
  if(management)coreManagementAirtime.spend(now,cost,MANAGEMENT_BUDGET_MS);
  ++coreTxCount;radio.clearPacketReceivedAction();
  const int16_t rc=radio.transmit(wire,size);coreLastSentMs=uptimeMs();
  radio.setPacketReceivedAction(onRx);
  const int16_t arm=radio.startReceive();
  if(arm!=RADIOLIB_ERR_NONE){++coreRxRearmFailures;coreRxRecoveryNeeded=true;}
  if(rc!=RADIOLIB_ERR_NONE){++coreTxErrors;coreRxRecoveryNeeded=true;}
  // Transmission success and RX rearm failure are separate facts: a valid ACK may follow.
  return rc;
}
void coreServiceManagementReply(void (*onRx)(void)){
  const uint64_t now=uptimeMs();if(!coreManagementReplyPending||now<coreManagementReplyReady)return;
  if(now>=coreManagementReplyDeadline||coreManagementReply.session!=managementSession()){
    coreManagementReplyPending=false;coreLogEvent("management_reply_expired");return;
  }
  const int rc=transmitFrame(coreManagementReply,onRx);
  if(rc==RADIOLIB_ERR_NONE)coreManagementReplyPending=false;
  else coreManagementReplyReady=now+(rc==-32000?1000:500);
}

bool coreRecoverRadio(void (*onRx)(void),const char *reason){
  const uint64_t now=uptimeMs();
  if(coreMaintenance||coreOtaInProgress||(coreLastRadioRecoveryMs&&now-coreLastRadioRecoveryMs<5000))return false;
  coreLastRadioRecoveryMs=now;++coreRadioRecoveries;
  bool ok=initRadio(onRx);if(!ok)++coreRadioRecoveryFailures;else coreRxRecoveryNeeded=false;
  coreLogEvent(ok?"radio_recovery_ok":"radio_recovery_error");
  Serial.printf("Radio recovery %s: %d\n",reason,ok);return ok;
}
bool readFrame(RainFrame &f){
  uint8_t wire[255];size_t length=radio.getPacketLength();
  if(!length||length>sizeof(wire)){++coreProtocolErrors;radio.standby();return false;}
  if(radio.readData(wire,length)!=RADIOLIB_ERR_NONE){++coreReadErrors;return false;}
  if(!rainwire::decode(wire,length,f)){++coreProtocolErrors;return false;}
  if(!validFrame(f)){++coreAuthErrors;return false;}
  return true;
}

void coreWakeDisplay(uint32_t durationMs) {
  if (!coreOledReady || !coreDisplayEnabled) return;
  oled.setPowerSave(0);
  coreOledOn = true;
  coreScreenUntilMs = millis() + durationMs;
}

void coreScreen(const String &line1, const String &line2,
                const String &line3, const String &line4,
                const String &line5, const String &line6) {
  if (!coreOledReady || !coreOledOn) return;
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  const String lines[] = {line1, line2, line3, line4};
  for (uint8_t i = 0; i < 4; ++i) {
    int tab=lines[i].indexOf('|');
    if(tab<0)oled.drawUTF8(0,10+10*i,lines[i].substring(0,21).c_str());
    else {
      String right=lines[i].substring(tab+1);
      oled.drawUTF8(0,10+10*i,lines[i].substring(0,tab).c_str());
      oled.drawUTF8(128-oled.getUTF8Width(right.c_str()),10+10*i,right.c_str());
    }
  }
  String quality=coreQuality<0?"--%":String(coreQuality)+"%";
  oled.setFont(u8g2_font_logisoso16_tf);
  int qualityWidth=oled.getStrWidth(quality.c_str());
  oled.drawStr(128-qualityWidth,63,quality.c_str());
  oled.setFont(u8g2_font_5x8_tf);
  const int columns=(128-qualityWidth-4)/5;
  oled.drawUTF8(0,52,line5.substring(0,columns).c_str());
  oled.drawUTF8(0,63,line6.substring(0,columns).c_str());
  oled.sendBuffer();
}

void coreInitDisplay() {
  pinMode(VEXT_CTRL, OUTPUT);
  digitalWrite(VEXT_CTRL, LOW);  // Heltec V3 Vext enabled.
  delay(90);
  Wire.begin(OLED_SDA, OLED_SCL);
  oled.setI2CAddress(0x3C * 2);
  oled.begin();
  coreOledReady = true;
  coreWakeDisplay(120000);
  if (!coreDisplayEnabled) oled.setPowerSave(1);
  coreScreen("LoraRainSensor " + coreRole, "Iniciando...", "", "", "", "");
}

String coreGeneratePassword() {
  const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String p;
  for (int i = 0; i < 18; i++) p += alphabet[esp_random() % (sizeof(alphabet) - 1)];
  return p;
}

String coreGenerateCsrf() {
  char buf[21];
  snprintf(buf, sizeof(buf), "%08lX%08lX", (unsigned long)esp_random(),
           (unsigned long)esp_random());
  return String(buf);
}

bool coreIsAuthenticated() {
  if (web.authenticate("admin", coreApPassword.c_str())) return true;
  web.requestAuthentication(DIGEST_AUTH, "LLUVIA", "Acceso restringido");
  return false;
}

String coreHtml() {
  String h = FPSTR(PORTAL_HTML);
  h.replace("__TOKEN__", coreCsrfToken);
  h.replace("__ROLE__", coreRole);
  h.replace("__VERSION__", FW_VERSION);
  h.replace("__DEVICE__",coreRole=="TX"?"Emisor":"Receptor");
  h.replace("__CONTROLS__", roleControlsHtml());
  return h;
}

void coreHandleUpload() {
  HTTPUpload &u = web.upload();
  if (u.status == UPLOAD_FILE_START) {
    coreOtaAuthenticated = web.authenticate("admin", coreApPassword.c_str()) &&
                           web.arg("token") == coreCsrfToken &&
                           u.filename.endsWith(".bin") &&
                           u.filename.indexOf(coreRole == "TX" ? "Emisor" : "Receptor") >= 0;
    coreOtaOk = false;
    if (!coreOtaAuthenticated) {
      Serial.println("OTA rejected (auth/token/filename)");
      return;
    }
    coreOtaInProgress = true;
    Serial.printf("OTA start: %s\n", u.filename.c_str());
    if (!esp_ota_get_next_update_partition(nullptr)) {
      coreOtaAuthenticated = false;
      coreOtaInProgress = false;
      Serial.println("OTA unavailable: no second app partition");
      return;
    }
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      coreOtaAuthenticated = false;
      coreOtaInProgress = false;
      Update.printError(Serial);
    } else {
      coreMaintenance = true;
      recordEvent("ota_start");
      beforeOta(); // Latched until reboot, including upload failure or cancellation.
    }
  } else if (u.status == UPLOAD_FILE_WRITE && coreOtaAuthenticated) {
    if (Update.write(u.buf, u.currentSize) != u.currentSize) {
      coreOtaAuthenticated = false;
      Update.abort();
      Serial.println("OTA write error");
    }
  } else if (u.status == UPLOAD_FILE_END) {
    if (coreOtaAuthenticated) coreOtaOk = Update.end(true);
    coreOtaInProgress = false;
    Serial.println(coreOtaOk ? "OTA completed" : "OTA incomplete/invalid");
    if (!coreOtaOk) Update.printError(Serial);
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    coreOtaInProgress = false;
    coreOtaOk = false;
    coreOtaAuthenticated = false;
  }
}

void coreConfigureWeb() {
  managementRoutes();
  web.on("/logs/prepare",HTTP_POST,[](){
    if(!corePostAllowed())return;
    if(web.arg("confirm")!="1"){web.send(400,"text/plain","Confirma la inicializacion en el dialogo");return;}
    corePrepareLog();
    web.send(coreLogReady?200:500,"text/plain",coreLogReady?"Memoria preparada. Reiniciando":coreLogError);
    if(coreLogReady)coreRebootAtMs=millis()+1500;
  });
  web.on("/time",HTTP_POST,[](){
    if(!corePostAllowed())return;uint64_t epoch;
    if(!readUnsigned("epoch_ms",epoch)||epoch<1577836800000ULL||epoch>4102444800000ULL){web.send(400,"text/plain","Marca temporal UTC invalida");return;}
    // Keep the radio airtime accounting clock untouched. UTC is an independent log offset.
    coreUtcOffsetMs=(int64_t)epoch-(int64_t)uptimeMs();
    coreUtcAvailable=true;
    web.send(200,"text/plain","Hora sincronizada para registro");
  });
  web.on("/logs.csv",HTTP_GET,[](){
    if(!coreIsAuthenticated())return;
    if(!coreLogReady){web.send(503,"text/plain","Registro no disponible");return;}
    web.sendHeader("Content-Disposition","attachment; filename=\"LoraRainSensor-"+coreRole+"-logs.csv\"");
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200,"text/csv; charset=utf-8","timestamp_utc_ms,uptime_ms,role,event,value\n");
    for(uint8_t i=0;i<2;++i){
      File f=LittleFS.open(coreLogPath((coreLogSlot+1+i)&1),"r");
      if(!f)continue;
      while(f.available()){String chunk;chunk.reserve(256);for(int k=0;k<256&&f.available();++k)chunk+=(char)f.read();web.sendContent(chunk);}
      f.close();
    }
    web.sendContent("");
  });
  web.on("/device", HTTP_POST, []() {
    if (!corePostAllowed()) return;
    if (web.arg("mode")!="prototype" && web.arg("mode")!="production") { web.send(400,"text/plain","Modo invalido"); return; }
    corePrototype=web.arg("mode")=="prototype";
    coreDisplayEnabled=web.arg("display")=="1";
    coreSaveDevice();
    if (coreDisplayEnabled) coreWakeDisplay(120000);
    else { oled.setPowerSave(1); coreOledOn=false; }
    if (web.arg("wifi")=="0") coreCloseAtMs=millis()+700;
    recordEvent("device_config");
    web.send(200,"text/plain","Guardado. Si apagas Wi-Fi, reinicia para reabrirlo.");
  });
  web.on("/restart", HTTP_POST, []() {
    if (!coreIsAuthenticated()) return;
    if (web.arg("token")!=coreCsrfToken) {web.send(403,"text/plain","Acceso denegado");return;}
    web.send(200,"text/plain","Reiniciando"); coreRebootAtMs=millis()+700;
  });
  web.on("/", HTTP_GET, []() {
    if (!coreIsAuthenticated()) return;
    web.send(200, "text/html; charset=utf-8", coreHtml());
  });
  web.on("/status", HTTP_GET, []() {
    if (!coreIsAuthenticated()) return;
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", getStatusJson());
  });
  web.on("/update", HTTP_POST, []() {
    if (!coreIsAuthenticated()) return;
    if (web.arg("token")!=coreCsrfToken || !coreOtaAuthenticated) {
      web.send(403, "text/plain", "OTA denied");
      return;
    }
    web.send( coreOtaOk ? 200 : 500, "text/plain",
              coreOtaOk ? "OK. Reiniciando." : "ERROR OTA. Ver consola.");
    if (coreOtaOk) coreRebootAtMs = millis() + 1500;
  }, coreHandleUpload);
  web.onNotFound([]() {
    if (!coreIsAuthenticated()) return;
    web.send(404, "text/plain", "No encontrado");
  });
}

void coreStartPortal(bool permanent) {
  if (coreApActive) return;
  coreApPermanent = permanent;
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);

  Preferences p;
  p.begin("rainwifi", false);
  coreApPassword = p.getString("password", "");
  if (coreApPassword.length() < 16) {
    coreApPassword = coreGeneratePassword();
    p.putString("password", coreApPassword);
  }
  p.end();

  char suffix[10];
  snprintf(suffix, sizeof(suffix), "%04lX", (unsigned long)(ESP.getEfuseMac() & 0xFFFFUL));
  p.begin("rainaccess",true);coreApSsid=p.getString("ssid", "LoraRainSensor-" + coreRole + "-" + suffix);
  struct Access {char ssid[33];char pass[64];} access{};
  bool loaded=p.getBytes("access",&access,sizeof(access))==sizeof(access);p.end();
  if(loaded){access.ssid[32]=0;access.pass[63]=0;coreApSsid=access.ssid;coreApPassword=access.pass;}memset(&access,0,sizeof(access));
  pinMode(0,INPUT_PULLUP);
  coreCsrfToken = coreGenerateCsrf();
  if (!WiFi.softAP(coreApSsid.c_str(), coreApPassword.c_str(), 6, false, 1)) {
    Serial.println("WIFI AP ERROR");
    return;
  }
  if (!coreRoutesReady) {
    coreConfigureWeb();
    configureRoleRoutes();
    coreRoutesReady = true;
  }
  web.begin();
  coreApActive = true;
  coreApStartMs = millis();
  Serial.printf("Portal: SSID=%s IP=%s\n", coreApSsid.c_str(), WiFi.softAPIP().toString().c_str());
  coreWakeDisplay(permanent ? 30000 : PORTAL_WINDOW_MS);
}

void coreStopPortal() {
  if (!coreApActive) return;
  web.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  coreApActive = false;
  Serial.println("WiFi mantenimiento cerrado");
}

void coreTickPortal() {
  static uint32_t recoveryHeld=0;
  if(!coreOtaInProgress&&digitalRead(0)==LOW){
    if(!recoveryHeld)recoveryHeld=millis();
    if(millis()-recoveryHeld>=5000){
      Preferences recovery;recovery.begin("rainaccess",false);recovery.clear();recovery.end();
      recovery.begin("rainwifi",false);recovery.remove("password");recovery.end();
      coreDisplayEnabled=true;coreSaveDevice();coreRebootAtMs=millis()+300;recoveryHeld=millis();
    }
  }else recoveryHeld=0;

  if(coreRebootAtMs && (int32_t)(millis()-coreRebootAtMs)>=0 && !coreOtaInProgress)ESP.restart();
  if (!coreApActive) return;
  web.handleClient();
  if (coreRebootAtMs && (int32_t)(millis() - coreRebootAtMs) >= 0) ESP.restart();
  if (coreCloseAtMs && (int32_t)(millis()-coreCloseAtMs)>=0 && !coreOtaInProgress) { coreStopPortal(); coreCloseAtMs=0; return; }
  if (!corePrototype && !coreApPermanent && !coreOtaInProgress &&
      millis() - coreApStartMs > PORTAL_WINDOW_MS) {
    coreStopPortal();
  }
}

void coreTickDisplay(bool onMains) {
  if (!coreOledReady || !coreOledOn || (coreApActive && coreOtaInProgress)) return;
  if (!corePrototype && !onMains && (int32_t)(millis() - coreScreenUntilMs) >= 0) {
    oled.setPowerSave(1);
    coreOledOn = false;
  }
}

void coreDisplayPortalIfNeeded() {
  if (!coreApActive || !coreOledOn || coreOtaInProgress) return;
  coreScreen("LoraRainSensor " + coreRole, coreApSsid, "Clave:", coreApPassword,
             "192.168.4.1", (corePrototype || coreApPermanent) ? "Portal activo" : "Temporal: 3 min");
}

String managementStatus();
String coreStatusFields() {
  return ",\"quality_pct\":"+String(coreQuality)+managementStatus() + ",\"prototype\":" + String(corePrototype?"true":"false") +
    ",\"display_enabled\":" + String(coreDisplayEnabled?"true":"false") +
    ",\"maintenance\":" + String(coreMaintenance?"true":"false") +
    ",\"uptime_ms\":\"" + u64(uptimeMs()) + "\"" +
    ",\"airtime_ms\":" + String(coreFrameAirtimeMs) +
    ",\"airtime_used_ms\":" + String(coreAirtime.used) +
    ",\"duty_wait_ms\":\"" + u64(coreDutyWaitMs()) + "\"" +
    ",\"tx_packets\":" + String(coreTxCount) +
    ",\"pair_fingerprint\":\""+corePairFingerprint()+"\""+
    ",\"radio_recoveries\":"+String(coreRadioRecoveries)+",\"radio_recovery_errors\":"+String(coreRadioRecoveryFailures)+
    ",\"rx_rearm_failures\":"+String(coreRxRearmFailures)+",\"rx_recovery_needed\":"+String(coreRxRecoveryNeeded?"true":"false")+
    ",\"storage_error\":\""+coreLogError+"\",\"storage_failures\":"+String(coreLogFailures)+",\"radio_read_errors\":"+String(coreReadErrors)+",\"radio_auth_errors\":"+String(coreAuthErrors)+",\"radio_protocol_errors\":"+String(coreProtocolErrors)+",\"radio_ready\":"+String(coreRadioReady?"true":"false")+",\"airtime_limit_ms\":"+String(RADIO_BUDGET_MS)+",\"log_enabled\":"+String(coreLogReady?"true":"false")+",\"log_bytes\":"+String(coreLogBytes())+
    ",\"tx_errors\":" + String(coreTxErrors) +
    ",\"duty_deferrals\":" + String(coreDutyDeferrals);
}
