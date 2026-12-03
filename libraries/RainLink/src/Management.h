#pragma once
#include "RainCore.h"
#include "RainCrypto.h"
// Management packets fit in one SX1262 packet: 216 bytes including HMAC.
// 100 encrypted bytes accommodate the maximum SSID and WPA2 password together.
struct __attribute__((packed)) Operational {
  uint32_t sampleMs, confirmMs, heartbeatMs, sleepMs;
  uint16_t on, off;
  uint8_t prototype, display, doWake, role;
  uint64_t uptime;
  uint32_t freeHeap,rxPackets,txPackets,errors;
  uint16_t ao,battery;
  int8_t doLevel;
  uint8_t wet,simulated,reserved;
};
struct __attribute__((packed)) ManagementData { uint8_t kind, result; uint8_t bytes[98]; };
static_assert(sizeof(Operational)+33+sizeof(uint32_t)<=98,"Snapshot and SSID fit in one encrypted reply");
static_assert(sizeof(ManagementData)==100,"Encrypted payload size");
bool applyOperational(const Operational &);
Operational getOperational();
uint32_t managementSensorRevision();
uint64_t managementSession();
void managementRxAction();
bool (*managementApplyTest)(uint8_t)=nullptr;
bool (*managementRelayTest)(bool)=nullptr; // Optional TX-only manual sensor command
bool (*managementReceiverConfig)(uint32_t,uint64_t,uint64_t)=nullptr;
void (*managementReceiverResult)(bool,const String&)=nullptr;
String mgRejectReason="Operacion no admitida";
uint8_t mgKind=0;
bool managementCanSend();
void (*managementOnRx)()=nullptr;
uint32_t managementOwnBoot=0;
uint64_t mgCounter=0,mgLimit=0,mgSession=0,mgNext=0,mgQueuedAt=0;
uint32_t mgSequence=0,mgHighest=0,mgPeerRevision=0;
RainFrame mgPending{},mgCached{};
bool mgWaiting=false,mgHaveCache=false;
uint8_t mgAttempts=0;
String mgState="Sin operaciones",mgPeerSsid;
Operational mgPeer{};
bool mgPeerKnown=false,mgPeerAsleep=false;
uint64_t mgLastReply=0,mgLastSeen=0;
uint32_t localId(){return coreRole=="TX"?TX_ID:RX_ID;}
bool validAccess(const char *ssid,const char *pass){
  size_t a=strnlen(ssid,33),b=strnlen(pass,64);
  if(a<1||a>32||b<16||b>63)return false;
  for(size_t i=0;i<a;++i)if((uint8_t)ssid[i]<32||(uint8_t)ssid[i]>126)return false;
  bool letter=false,digit=false;
  for(size_t i=0;i<b;++i){uint8_t c=pass[i];if(c<33||c>126)return false;letter|=(c>='a'&&c<='z')||(c>='A'&&c<='Z');digit|=c>='0'&&c<='9';}
  return letter&&digit;
}
bool saveAccess(const char *ssid,const char *pass){
  if(!validAccess(ssid,pass))return false;
  struct Access {char ssid[33];char pass[64];} a{};
  strlcpy(a.ssid,ssid,33);strlcpy(a.pass,pass,64);
  Preferences p;if(!p.begin("rainaccess",false))return false;
  bool ok=p.putBytes("access",&a,sizeof(a))==sizeof(a);p.end();
  if(ok)coreRebootAtMs=millis()+20000; // ACK precedes AP restart; duplicate requests reuse cached reply.
  memset(&a,0,sizeof(a));return ok;
}
bool mgNonce(uint8_t *nonce){
  if(mgCounter==mgLimit){
    Preferences p;if(!p.begin("rainnonce",false))return false;
    uint64_t base=p.getULong64("next",0);
    bool ok=base<=UINT64_MAX-1024&&p.putULong64("next",base+1024)==8;p.end();
    if(!ok)return false;mgCounter=base;mgLimit=base+1024;
  }
  uint32_t id=localId();memcpy(nonce,&id,4);uint64_t n=mgCounter++;memcpy(nonce+4,&n,8);return true;
}
bool mgSeal(RainFrame &f,const ManagementData &data){
  uint8_t key[32];if(!corePaired||!raincrypto::derive(PAIR_KEY,key)||!mgNonce(f.payload))return false;
  bool ok=raincrypto::crypt(true,key,f.payload,reinterpret_cast<const uint8_t*>(&f),offsetof(RainFrame,payload),reinterpret_cast<const uint8_t*>(&data),f.payload+12,f.payload+112);
  memset(key,0,32);return ok;
}
bool mgOpen(const RainFrame &f,ManagementData &data){
  uint8_t key[32];if(!corePaired||!raincrypto::derive(PAIR_KEY,key))return false;
  uint8_t tag[16];memcpy(tag,f.payload+112,16);
  bool ok=raincrypto::crypt(false,key,f.payload,reinterpret_cast<const uint8_t*>(&f),offsetof(RainFrame,payload),f.payload+12,reinterpret_cast<uint8_t*>(&data),tag);
  memset(key,0,32);return ok;
}
bool managementQueue(const ManagementData &data){
  if(mgWaiting)return false;
  mgPending=newFrame(7,localId(),managementOwnBoot,++mgSequence,0);
  if(!mgSequence){mgState="Contador agotado; reiniciar";return false;}mgPending.event=mgSequence;
  memcpy(mgPending.payload,&data,sizeof(data)); // RAM only; encrypted once a session is available.
  mgKind=data.kind;mgWaiting=true;mgAttempts=0;mgNext=0;mgQueuedAt=uptimeMs();mgState="Pendiente de envio";return true;
}
bool managementQueueReceiver(uint32_t config,uint64_t duration,uint64_t timeout){
  ManagementData d{};d.kind=6;memcpy(d.bytes,&config,4);memcpy(d.bytes+4,&duration,8);memcpy(d.bytes+12,&timeout,8);return managementQueue(d);
}
void managementComplete(bool success,const String &message){
  mgWaiting=false;mgState=message;
  if(mgKind==6&&managementReceiverResult)managementReceiverResult(success,message);
  memset(&mgPending,0,sizeof(mgPending));
}
void managementSnapshot(ManagementData &d){
  auto op=getOperational();memset(d.bytes,0,sizeof(d.bytes));memcpy(d.bytes,&op,sizeof(op));
  memcpy(d.bytes+sizeof(op),coreApSsid.c_str(),coreApSsid.length());
  uint32_t revision=managementSensorRevision();memcpy(d.bytes+sizeof(op)+33,&revision,sizeof(revision));
}
void managementObserveState(const RainFrame &f){
  if(!mgPeerKnown)return;
  bool manual=f.flags&STATE_SIMULATED;
  if((mgPeer.reserved&1)&&(f.echo!=mgPeerRevision||manual!=bool(mgPeer.simulated)||(manual&&f.wet!=mgPeer.wet)))return;
  mgPeer.reserved=(mgPeer.reserved&~1)|2;mgPeerRevision=f.echo;
  mgPeer.wet=f.wet;mgPeer.simulated=manual;mgPeer.ao=f.ao;
}
bool managementProcess(const RainFrame &f){
  if(f.type!=7&&f.type!=8)return false;
  uint64_t session=managementSession();
  if(!session||f.session!=session||f.sender!=(localId()==TX_ID?RX_ID:TX_ID))return true;
  if(mgSession!=session){mgSession=session;mgHighest=0;mgHaveCache=false;}
  if(f.type==7&&mgHaveCache&&f.seq==mgHighest&&f.event==mgCached.event){coreQueueManagementReply(mgCached);return true;}
  if(f.type==7&&f.seq<=mgHighest)return true;
  ManagementData d{};if(!mgOpen(f,d))return true;
  if(f.type==8){
    if(!mgWaiting||f.event!=mgPending.event)return true;
    mgLastReply=uptimeMs();
    char failure[99]{};if(!d.result)memcpy(failure,d.bytes,98);
    managementComplete(d.result==1,d.result==1?String("Aplicada"):String("Fallida: ")+(failure[0]?failure:"Rechazada por el remoto"));
    if((d.kind==0||d.kind==1||d.kind==4||d.kind==5)&&d.result){memcpy(&mgPeer,d.bytes,sizeof(mgPeer));mgPeerKnown=true;char ssid[33]{};memcpy(ssid,d.bytes+sizeof(mgPeer),32);mgPeerSsid=ssid;memcpy(&mgPeerRevision,d.bytes+sizeof(mgPeer)+33,sizeof(mgPeerRevision));}
    if(d.kind==2&&d.result){char name[33]{};memcpy(name,d.bytes,32);mgPeerSsid=name;}
    if((d.kind==5||d.kind==6)&&d.result&&coreRole=="TX")managementRxAction();
    memset(&mgPending,0,sizeof(mgPending));return true;
  }
  bool ok=false;mgRejectReason="Operacion no admitida en este modo";
  if(!coreMaintenance){
    if(d.kind==0){managementSnapshot(d);ok=true;}
    if(d.kind==1){Operational op;memcpy(&op,d.bytes,sizeof(op));ok=applyOperational(op);}
    if(d.kind==2){char ssid[33]{},pass[64]{};memcpy(ssid,d.bytes,33);memcpy(pass,d.bytes+33,64);
      ok=saveAccess(ssid,pass);memset(pass,0,sizeof(pass));memset(d.bytes,0,sizeof(d.bytes));memcpy(d.bytes,ssid,32);}
    if(d.kind==3){managementRxAction();ok=true;memset(d.bytes,0,sizeof(d.bytes));}
    if(d.kind==6){uint32_t config;uint64_t duration,timeout;memcpy(&config,d.bytes,4);memcpy(&duration,d.bytes+4,8);memcpy(&timeout,d.bytes+12,8);ok=managementReceiverConfig&&managementReceiverConfig(config,duration,timeout);}
    if(d.kind==5){ok=managementRelayTest&&managementRelayTest(d.bytes[0]!=0);memset(d.bytes,0,sizeof(d.bytes));}
    if(d.kind==4){ok=managementApplyTest&&managementApplyTest(d.bytes[0]);memset(d.bytes,0,sizeof(d.bytes));}
  }
  if(!ok){memset(d.bytes,0,sizeof(d.bytes));memcpy(d.bytes,mgRejectReason.c_str(),min((size_t)97,mgRejectReason.length()));}
  if(ok&&(d.kind==1||d.kind==4||d.kind==5))managementSnapshot(d);
  if(ok&&d.kind)recordEvent("remote_change_applied");
  d.result=ok;mgCached=newFrame(8,localId(),managementOwnBoot,++mgSequence,session);mgCached.event=f.event;
  if(mgSeal(mgCached,d)){mgHighest=f.seq;mgHaveCache=true;coreQueueManagementReply(mgCached);}
  memset(&d,0,sizeof(d));return true;
}
void managementTick(){
  if(coreMaintenance)return;
  if(managementCanSend()&&uptimeMs()-coreLastSentMs>=250)coreServiceManagementReply(managementOnRx);
  if(!mgWaiting)return;
  uint64_t session=managementSession(),now=uptimeMs();
  if(mgQueuedAt&&now-mgQueuedAt>60000ULL){
    managementComplete(false,"Sin confirmacion: operacion expirada");coreLogEvent("management_expired");return;
  }
  if(!session){
    if(mgAttempts){managementComplete(false,"Sin confirmacion: sesion perdida");coreLogEvent("management_session_lost");return;}
    mgState="Esperando dispositivo";return;
  }
  if(now<mgNext||!managementCanSend()||now-coreLastSentMs<250)return;
  coreServiceManagementReply(managementOnRx);if(coreManagementReplyPending)return;
  if(coreRole=="RX"&&mgPeerAsleep&&(!mgLastSeen||now-mgLastSeen>2000)){mgState="Esperando dispositivo";return;}
  if(mgAttempts>=3){managementComplete(false,"Sin confirmacion: tres intentos sin respuesta");coreLogEvent("management_unconfirmed");return;}
  if(!mgAttempts){ManagementData d;memcpy(&d,mgPending.payload,sizeof(d));mgPending.session=session;
    if(!mgSeal(mgPending,d))managementComplete(false,"Error criptografico");memset(&d,0,sizeof(d));if(!mgWaiting)return;}
  if(mgPending.session!=session){managementComplete(false,"Sin confirmacion: sesion cambiada");return;}
  int rc=transmitFrame(mgPending,managementOnRx);
  if(rc==-32000){mgState="Pendiente: presupuesto de radio";mgNext=now+1000;return;}++mgAttempts;mgNext=now+5000;mgState="Pendiente de confirmacion";
}
String jsonEscape(String v){v.replace("\\","\\\\");v.replace("\"","\\\"");return v;}
String managementStatus(){
  return ",\"management_id\":"+String(mgSequence)+",\"remote_state_confirmed\":"+String(mgPeer.reserved&2?"true":"false")+",\"management_pending\":"+String(mgWaiting?"true":"false")+",\"remote_manual_pending\":"+String(mgPeer.reserved&1?"true":"false")+",\"paired\":"+String(corePaired?"true":"false")+",\"ssid\":\""+jsonEscape(coreApSsid)+"\",\"management_state\":\""+jsonEscape(mgState)+"\",\"remote_ssid\":\""+jsonEscape(mgPeerSsid)+"\",\"remote_known\":"+String(mgPeerKnown?"true":"false")+
    ",\"remote_wet\":"+String(mgPeer.wet?"true":"false")+",\"remote_simulated\":"+String(mgPeer.simulated?"true":"false")+
    ",\"remote_last_reply_age_ms\":"+(mgLastReply?"\""+u64(uptimeMs()-mgLastReply)+"\"":String("null"))+
    ",\"remote_sample\":"+String(mgPeer.sampleMs)+",\"remote_confirm_ms\":"+String(mgPeer.confirmMs)+",\"remote_heartbeat_ms\":"+String(mgPeer.heartbeatMs)+",\"remote_sleep_ms\":"+String(mgPeer.sleepMs)+
    ",\"remote_on\":"+String(mgPeer.on)+",\"remote_off\":"+String(mgPeer.off)+",\"remote_prototype\":"+String(mgPeer.prototype?1:0)+",\"remote_dowake\":"+String(mgPeer.doWake?1:0)+
    ",\"remote_uptime_ms\":\""+u64(mgPeer.uptime)+"\",\"remote_free_heap\":"+String(mgPeer.freeHeap)+",\"remote_ao\":"+String(mgPeer.ao)+",\"remote_do\":"+String(mgPeer.doLevel)+",\"remote_battery_mv\":"+String(mgPeer.battery)+",\"remote_rx_packets\":"+String(mgPeer.rxPackets)+",\"remote_tx_packets\":"+String(mgPeer.txPackets)+",\"remote_errors\":"+String(mgPeer.errors)+
    ",\"free_heap\":"+String(ESP.getFreeHeap());
}
void managementRoutes(){
  web.on("/link-refresh",HTTP_POST,[](){if(!corePostAllowed())return;requestLink();web.send(202,"text/plain","Medicion solicitada; espera una respuesta LoRa nueva");});
  web.on("/pair",HTTP_POST,[](){if(!corePostAllowed())return;String key=web.arg("key");uint8_t bytes[32];
    if(key.length()!=64){web.send(400,"text/plain","Se requieren 64 digitos hexadecimales");return;}
    for(int i=0;i<32;++i){char part[3]={key[2*i],key[2*i+1],0};char *end;bytes[i]=strtoul(part,&end,16);if(*end||!isxdigit(part[0])||!isxdigit(part[1])){web.send(400,"text/plain","Clave invalida");return;}}
    Preferences p;p.begin("raindevice",false);bool ok=p.putBytes("key",bytes,32)==32;p.end();memset(bytes,0,32);
    if(ok)coreLogEvent("pair_key_changed");
    web.send(ok?200:500,"text/plain",ok?"Clave guardada. Reiniciando":"Error de memoria");if(ok)coreRebootAtMs=millis()+1000;
  });
  web.on("/access",HTTP_POST,[](){if(!corePostAllowed())return;String ssid=web.arg("ssid"),pass=web.arg("password");
    if(!validAccess(ssid.c_str(),pass.c_str())){web.send(400,"text/plain","SSID: 1–32 ASCII; clave: 16–63 ASCII sin espacios, letras y numeros");return;}
    bool remote=web.arg("target")=="remote",ok;
    if(remote){ManagementData d{};d.kind=2;memcpy(d.bytes,ssid.c_str(),ssid.length());memcpy(d.bytes+33,pass.c_str(),pass.length());ok=managementQueue(d);memset(&d,0,sizeof(d));}
    else ok=saveAccess(ssid.c_str(),pass.c_str());
    pass="";web.send(ok?202:409,"text/plain",ok?(remote?"Cambio cifrado pendiente de aplicacion remota":"Guardado. Reconecta al nuevo SSID tras el reinicio"):"No se pudo guardar o hay otra operacion pendiente");
  });
  web.on("/remote-simulate",HTTP_POST,[](){
    if(!corePostAllowed())return;
    if(coreRole!="RX"){web.send(400,"text/plain","Disponible desde el receptor para administrar el emisor");return;}
    String value=web.arg("value");int command=value=="off"?0:value=="wet"?1:value=="dry"?2:value=="sensor"?3:-1;
    if(command<0){web.send(400,"text/plain","Orden de prueba invalida");return;}
    ManagementData data{};data.kind=4;data.bytes[0]=command;
    bool ok=managementQueue(data);
    web.send(ok?202:409,"text/plain",ok?"Orden manual pendiente de confirmacion del emisor":"Hay otra operacion remota pendiente");
  });
  web.on("/remote-read",HTTP_POST,[](){if(!corePostAllowed())return;ManagementData d{};d.kind=0;bool ok=managementQueue(d);web.send(ok?202:409,"text/plain",ok?"Consulta pendiente":"Operacion pendiente");});
  web.on("/remote-settings",HTTP_POST,[](){if(!corePostAllowed())return;
    Operational op{};uint64_t a,b,c,d,on,off,mode,wake;
    if(!readUnsigned("remote_sample",a)||!readUnsigned("remote_confirm_ms",b)||!readUnsigned("remote_heartbeat_ms",c)||!readUnsigned("remote_sleep_ms",d)||!readUnsigned("remote_on",on)||!readUnsigned("remote_off",off)||!readUnsigned("remote_prototype",mode)||!readUnsigned("remote_dowake",wake)||
       a>60000||a<10||b>60000||c<1000||c>86400000||d<1000||d>86400000||on>3900||off>4095||off<=on||mode>1||wake>1){web.send(400,"text/plain","Parametros invalidos");return;}
    op.sampleMs=a;op.confirmMs=b;op.heartbeatMs=c;op.sleepMs=d;op.on=on;op.off=off;op.prototype=mode;op.doWake=wake;op.display=1;op.role=1;
    ManagementData data{};data.kind=1;memcpy(data.bytes,&op,sizeof(op));bool ok=managementQueue(data);web.send(ok?202:409,"text/plain",ok?"Configuracion pendiente de aplicacion":"Operacion pendiente");
  });
}
