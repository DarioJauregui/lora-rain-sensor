#include <Arduino.h>
#include <RainCore.h>
#include <Controls.h>
#include <Management.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

constexpr uint8_t relayPin=5;
constexpr bool contactNc=true,relayInputLow=false,activeCoil=true;
rain::RelayControl control;
rain::Pulse &pulse=control.pulse;
bool &controlArmed=control.enabled,&coilOn=control.coil,&haveState=control.haveState,&lastRain=control.wet;
uint8_t &lossPolicy=control.loss;
uint64_t &lossTimeoutMs=control.lossMs,&lastFresh=control.lastState,&relayStateSinceMs=control.changedAt;
bool simulated=false,sessionReady=false,commsLost=true,relayTestRunning=false;
bool lastPhysicalCoil=false,loggedLinkLost=true,loggedRelayActive=true;
uint64_t lastResyncMs=0,lastRadioProbeMs=0,wetStateSinceMs=0,receiverSession=0,senderNonce=0;
uint32_t ownBoot=0,senderBoot=0,ownSeq=0,highestSeq=0,lastEvent=0,peerHeartbeatMs=5000;
uint8_t lastControlError=0;
uint32_t rxCount=0,duplicates=0,authRejects=0;
uint16_t lastAO=0,lastBatteryMv=0;
float lastRssi=-150,lastSnr=-20;
volatile bool rxInterrupt=false;
RainFrame queuedReply{};bool replyPending=false;uint64_t replyReadyMs=0;
uint32_t replyDeferred=0,replySent=0,replySendErrors=0;
struct RelayEvent {uint64_t at;bool coil;};
rain::Queue<RelayEvent,16> relayEvents;
uint32_t relayLogOverflows=0;
SemaphoreHandle_t controlMutex=nullptr;
struct ControlGuard {ControlGuard(){xSemaphoreTake(controlMutex,portMAX_DELAY);}~ControlGuard(){xSemaphoreGive(controlMutex);}};
void IRAM_ATTR onRadioReceive(){rxInterrupt=true;}
void recordEvent(const char *event){Serial.printf("%llu %s\n",(unsigned long long)uptimeMs(),event);coreLogEvent(event);}
void setPhysicalCoil(bool on){
  digitalWrite(relayPin,on?HIGH:LOW);
  if(lastPhysicalCoil!=on&&!relayEvents.push({uptimeMs(),on}))++relayLogOverflows;
  lastPhysicalCoil=on;
}
void serviceRelayLog(){
  RelayEvent event;
  for(;;){bool available;{ControlGuard lock;available=relayEvents.pop(event);}if(!available)break;
    coreLogEvent(event.coil?"coil_energized_nc_open":"coil_deenergized_nc_closed",event.coil?HIGH:LOW,event.at);
  }
}
void applyControl(){
  control.tick(uptimeMs(),coreMaintenance);commsLost=!haveState||uptimeMs()-lastFresh>lossTimeoutMs;
  relayTestRunning=control.test;setPhysicalCoil(control.coil);
}
void controlTask(void *){for(;;){{ControlGuard lock;applyControl();}vTaskDelay(1);}}
bool relayActive(){return !coilOn;} // Rel ON = expected COM-NC continuity, without feedback.
bool rxLinkOk(){return haveState&&uptimeMs()-lastFresh<(uint64_t)peerHeartbeatMs*3+10000;}
struct __attribute__((packed)) ReceiverSettings {uint32_t magic;uint64_t duration,timeout;uint8_t policy,loss,enabled,follow;};
bool saveReceiver(const ReceiverSettings &settings);
bool saveReceiver(const ReceiverSettings &settings){Preferences p;if(!p.begin("rainrx3",false))return false;bool ok=p.putBytes("settings",&settings,sizeof(settings))==sizeof(settings);p.end();return ok;}
void loadSettings(){
  ReceiverSettings s{};Preferences p;if(!p.begin("rainrx3",true))return;
  size_t n=p.getBytes("settings",&s,sizeof(s));p.end();
  if(n!=sizeof(s)||s.magic!=0x52585333||s.policy>2||s.loss>2||s.enabled>1||s.follow>1||s.timeout<1000||s.timeout>UINT32_MAX)return;
  pulse.durationMs=s.duration;pulse.policy=s.policy;control.loss=s.loss;control.lossMs=s.timeout;control.enabled=s.enabled;control.follow=s.follow;
}
bool configureReceiver(uint32_t config,uint64_t duration,uint64_t timeout,bool reset){
  lastControlError=0;if(reset)return true;
  if((config&~0x4dfUL)||((config>>1)&3)>2||((config>>3)&3)>2||timeout<1000||timeout>UINT32_MAX){lastControlError=1;return false;}
  ReceiverSettings saved{0x52585333,duration,timeout,(uint8_t)((config>>1)&3),(uint8_t)((config>>3)&3),(uint8_t)(config&1),(uint8_t)((config>>10)&1)};
  if(!saveReceiver(saved)){lastControlError=2;recordEvent("settings_write_error");return false;}
  {ControlGuard lock;control.enabled=saved.enabled;control.follow=saved.follow;control.loss=saved.loss;control.lossMs=timeout;
    pulse={};pulse.durationMs=duration;pulse.policy=saved.policy;if(haveState)pulse.observe(lastRain,false,uptimeMs());applyControl();}
  recordEvent("receiver_config");return true;
}
bool managedReceiverConfig(uint32_t config,uint64_t duration,uint64_t timeout){
  bool ok=configureReceiver(config,duration,timeout,false);
  if(!ok)mgRejectReason=lastControlError==2?"Error al guardar configuracion en NVS RX":"Configuracion de receptor invalida";
  return ok;
}
bool localRelayTest(bool on){
  if(!corePrototype||coreMaintenance){mgRejectReason="Prueba local disponible en Prototipo y fuera de mantenimiento";return false;}
  {ControlGuard lock;control.localTest(on,uptimeMs());applyControl();}
  recordEvent(on?"relay_test_coil_on":"relay_test_coil_off");return true;
}
void beforeStorageFormat(){}
void beforeOta(){ControlGuard lock;control.tick(uptimeMs(),true);setPhysicalCoil(false);recordEvent("maintenance_latched");}
String roleControlsHtml(){
  return "<section><h2>Relé · COM-NC</h2><div class='grid'>"
    "<div class='metric'><span>Continuidad esperada</span><b id='relayLocalState'>—</b><small id='relayLocalAge'></small></div>"
    "<div class='metric'><span>GPIO5 / bobina</span><b id='relayElectricalState'>—</b><small id='relayPinInfo'></small></div>"
    "</div><div class='actions'><button data-command='/relay-test' data-value='on'>Energizar bobina (2 s)</button>"
    "<button data-command='/relay-test' data-value='off'>Desenergizar bobina (2 s)</button></div><p id='relayTestHelp'></p>"
    "<small>Prueba local, independiente de LoRa. Después vuelve al estado automático vigente. GPIO5 HIGH energiza bobina y abre NC.</small></section>"+pulseControls();
}
void configureRoleRoutes(){
  web.on("/relay-test",HTTP_POST,[](){if(!corePostAllowed())return;
    String value=web.arg("value");if(value!="on"&&value!="off"){web.send(400,"text/plain","Orden invalida");return;}
    bool ok=localRelayTest(value=="on");web.send(ok?200:409,"text/plain",ok?"Aplicada: prueba local durante 2 s":"Prueba disponible en Prototipo y fuera de mantenimiento");});
  web.on("/receiver",HTTP_POST,[](){if(!corePostAllowed())return;uint64_t enabled,follow,policy,loss,seconds,duration;
    if(!readUnsigned("armed",enabled)||!readUnsigned("follow",follow)||!readUnsigned("policy",policy)||!readUnsigned("loss",loss)||!readUnsigned("loss_seconds",seconds)||!readDuration(duration)||enabled>1||follow>1||policy>2||loss>2||seconds<1||seconds>UINT32_MAX/1000){web.send(400,"text/plain","Configuracion invalida");return;}
    bool ok=configureReceiver(enabled|(policy<<1)|(loss<<3)|64|128|(follow<<10),duration,seconds*1000,false);
    web.send(ok?200:500,"text/plain",ok?"Aplicada y guardada":"Error al guardar; se conserva la configuracion anterior");});
}
uint32_t configWord(){return (controlArmed?1:0)|(pulse.policy<<1)|(lossPolicy<<3)|64|128|(control.follow?1024:0);}
String getStatusJson(){
  ControlGuard lock;
  return "{\"boot_id\":"+String(ownBoot)+",\"state_valid\":"+String(haveState?"true":"false")+",\"role\":\"RX\",\"version\":\""+String(FW_VERSION)+"\",\"wet\":"+String(lastRain?"true":"false")+
    ",\"simulated\":"+String(simulated?"true":"false")+",\"wet_state_age_ms\":\""+u64(wetStateSinceMs?uptimeMs()-wetStateSinceMs:0)+"\""+
    ",\"relay_state_age_ms\":\""+u64(relayStateSinceMs?uptimeMs()-relayStateSinceMs:0)+"\""+",\"relay_pin\":"+String(relayPin)+",\"ao\":"+String(lastAO)+",\"battery_mv\":"+String(lastBatteryMv)+
    ",\"link_ok\":"+String(rxLinkOk()?"true":"false")+",\"comms_lost\":"+String(commsLost?"true":"false")+",\"peer_heartbeat_ms\":"+String(peerHeartbeatMs)+",\"ack_age_ms\":"+(haveState?u64(uptimeMs()-lastFresh):String("null"))+
    ",\"rssi_dbm\":"+String(lastRssi,1)+",\"snr_db\":"+String(lastSnr,1)+",\"rx_known\":true,\"rx_armed\":"+String(controlArmed?"true":"false")+
    ",\"contact_nc\":"+String(contactNc?"true":"false")+",\"relay_input_low\":"+String(relayInputLow?"true":"false")+",\"rx_coil\":"+String(coilOn?"true":"false")+",\"rx_active\":"+String(relayActive()?"true":"false")+
    ",\"follow\":"+String(control.follow?1:0)+",\"rx_restored\":false,\"rx_maintenance\":"+String(coreMaintenance?"true":"false")+
    ",\"remaining_ms\":\""+u64(control.follow?0:pulse.remaining(uptimeMs()))+"\",\"pulse_ms\":\""+u64(pulse.durationMs)+"\""+
    ",\"policy\":"+String(pulse.policy)+",\"loss\":"+String(lossPolicy)+",\"polarity\":"+String(activeCoil?1:0)+",\"loss_seconds\":"+u64(lossTimeoutMs/1000)+
    ",\"relay_test\":"+String(relayTestRunning?"true":"false")+",\"relay_output_high\":"+String(digitalRead(relayPin)==HIGH?"true":"false")+
    ",\"relay_active_high\":"+String(relayInputLow?"false":"true")+
    ",\"reply_deferred\":"+String(replyDeferred)+",\"reply_sent\":"+String(replySent)+",\"reply_errors\":"+String(replySendErrors)+
    ",\"relay_log_overflows\":"+String(relayLogOverflows)+",\"rx_packets\":"+String(rxCount)+",\"duplicates\":"+String(duplicates)+",\"auth_rejects\":"+String(authRejects)+
    ",\"sf\":"+String(LORA_SF)+",\"frequency_mhz\":"+String(LORA_FREQUENCY_MHZ,3)+coreStatusFields()+"}";
}
// ACK y desafíos diferidos: conservamos la respuesta al agotar el tiempo de emisión.
void scheduleReply(const RainFrame &f){
  queuedReply=f;replyPending=true;replyReadyMs=uptimeMs()+75;
}
void serviceReply(){
  if(!replyPending||!coreRadioReady||uptimeMs()<replyReadyMs)return;
  const int16_t rc=transmitFrame(queuedReply,onRadioReceive);
  if(rc==RADIOLIB_ERR_NONE){replyPending=false;++replySent;return;}
  if(rc==-32000){++replyDeferred;replyReadyMs=uptimeMs()+min((uint64_t)10000,coreDutyWaitMs()+250);return;}
  ++replySendErrors;replyReadyMs=uptimeMs()+500;
}
void sendChallenge(){
  auto f=newFrame(FRAME_CHALLENGE,RX_ID,ownBoot,++ownSeq,receiverSession);f.echo=senderNonce;
  scheduleReply(f);radio.startReceive();
}
void sendAck(uint32_t seq,bool config=false,bool rejected=false){
  auto f=newFrame(FRAME_ACK,RX_ID,ownBoot,++ownSeq,receiverSession);f.ackSeq=seq;
  {ControlGuard lock;f.wet=lastRain?1:0;f.event=lastEvent;f.config=configWord();f.pulseMs=pulse.durationMs;f.remainingMs=control.follow?0:pulse.remaining(uptimeMs());f.echo=lossTimeoutMs;
    if(controlArmed)f.flags|=ACK_RELAY_ARMED;if(coilOn)f.flags|=ACK_COIL_ON;if(relayActive())f.flags|=ACK_ACTIVE;
    if(rejected&&!coreMaintenance&&lastControlError==2)f.flags|=ACK_STORAGE_ERROR;
    if(coreMaintenance)f.flags|=ACK_MAINTENANCE;if(config)f.flags|=ACK_CONFIG;if(rejected)f.flags|=ACK_REJECTED;
    f.peerRssi10=roundf(lastRssi*10);f.peerSnr10=roundf(lastSnr*10);}
  scheduleReply(f);radio.startReceive();
}
void processReceived(){
  if(!rxInterrupt)return;rxInterrupt=false;RainFrame f{};
  uint32_t authBefore=coreAuthErrors;
  if(!readFrame(f)){if(coreAuthErrors!=authBefore)++authRejects;recordEvent(coreAuthErrors!=authBefore?"authentication_error":"radio_frame_error");radio.startReceive();return;}
  if(managementProcess(f)){radio.startReceive();return;}
  if(f.sender!=TX_ID){radio.startReceive();return;}
  if(f.type==FRAME_HELLO&&f.session){
    // Fresh unpredictable challenge authenticates states; boot counters need not survive a flash erase.
    if(!sessionReady||senderBoot!=f.boot||senderNonce!=f.session){
      if(!sessionReady||senderBoot!=f.boot){mgPeerKnown=false;mgPeer={};mgPeerRevision=0;}
      senderBoot=f.boot;senderNonce=f.session;receiverSession=random64();if(!receiverSession)receiverSession=1;
      sessionReady=true;highestSeq=0;replyPending=false;
    }
    sendChallenge();return;
  }
  if(!sessionReady||f.boot!=senderBoot||f.session!=receiverSession){
    if((f.type==FRAME_STATE||f.type==FRAME_CONFIG)&&(!lastResyncMs||uptimeMs()-lastResyncMs>=1000)){
      auto request=newFrame(FRAME_RESYNC,RX_ID,ownBoot,++ownSeq,0);request.ackSeq=f.seq;request.echo=f.boot;
      lastResyncMs=uptimeMs();scheduleReply(request);
    }
    radio.startReceive();return;
  }
  if(f.seq<highestSeq){radio.startReceive();return;}
  if(f.seq==highestSeq&&highestSeq){++duplicates;sendAck(f.seq,f.type==FRAME_CONFIG);return;}
  if(f.type==FRAME_MAINT){highestSeq=f.seq;recordEvent("sender_maintenance");radio.startReceive();return;}
  if(coreMaintenance){sendAck(f.seq,false,true);return;}
  if(f.type==FRAME_CONFIG){
    if(configureReceiver(f.config,f.pulseMs,f.echo,f.flags&1)){highestSeq=f.seq;sendAck(f.seq,true);}
    else sendAck(f.seq,false,true);return;
  }
  if(f.type!=FRAME_STATE||f.wet>1){radio.startReceive();return;}
  {ControlGuard lock;
    highestSeq=f.seq;lastFresh=uptimeMs();mgLastSeen=lastFresh;mgPeerAsleep=f.flags&4;
    if(!haveState||lastRain!=(f.wet!=0))wetStateSinceMs=lastFresh;
    haveState=true;commsLost=false;lastRain=f.wet;simulated=f.flags&STATE_SIMULATED;
    if(f.ackSeq>=1&&f.ackSeq<=86400)peerHeartbeatMs=f.ackSeq*1000;
    managementObserveState(f);
    lastAO=f.ao;lastBatteryMv=f.batteryMv;lastRssi=radio.getRSSI();lastSnr=radio.getSNR();++rxCount;
    bool event=f.event&&f.event!=lastEvent;control.observe(lastRain,event,lastFresh);if(event)lastEvent=f.event;applyControl();
  }
  sendAck(f.seq);
}
void setup(){
  Serial.begin(115200);coreRole="RX";coreLoadDevice();loadSettings();
  digitalWrite(relayPin,LOW);
  pinMode(relayPin,OUTPUT);relayStateSinceMs=uptimeMs();
  coreInitLog();
  controlMutex=xSemaphoreCreateMutex();if(!controlMutex)while(true)delay(1000);
  if(xTaskCreate(controlTask,"relay",4096,nullptr,2,nullptr)!=pdPASS){coreMaintenance=true;while(true)delay(1000);}
  coreInitDisplay();ownBoot=esp_random();managementOwnBoot=ownBoot;managementOnRx=onRadioReceive;managementRelayTest=localRelayTest;managementReceiverConfig=managedReceiverConfig;
  initRadio(onRadioReceive);coreLogEvent("boot",(int32_t)ownBoot);
  coreStartPortal(false);
}
void loop(){
  if(coreRadioReady){processReceived();serviceReply();managementTick();}
  serviceRelayLog();coreTickPortal();
  const uint64_t radioNow=uptimeMs();
  bool hasRecent=false, lostNow=true, relayNow=false;
  {ControlGuard lock;hasRecent=haveState;lostNow=commsLost;relayNow=relayActive();}
  if(hasRecent&&lostNow&&!loggedLinkLost){loggedLinkLost=true;recordEvent("link_lost");}
  if(hasRecent&&!lostNow&&loggedLinkLost){loggedLinkLost=false;recordEvent("link_restored");}
  if(!coreMaintenance&&(!coreRadioReady||coreRxRecoveryNeeded))coreRecoverRadio(onRadioReceive,"RX driver error");
  static uint64_t lastScreen=0;uint64_t now=uptimeMs();
  if(now-lastScreen>=1000){lastScreen=now;
    if(coreApActive&&now<30000)coreDisplayPortalIfNeeded();else {
      ControlGuard lock;coreQuality=rain::quality(lastRssi,lastSnr,rxLinkOk(),rxCount,rxCount);coreTimer=!control.follow&&pulse.active?"Temp "+compactTime(pulse.remaining(now)):"Temp --";coreScreen("LoraRainSensor RX",String("Rel ")+(relayActive()?"ON":"OFF")+"|GPIO "+String(relayPin),String(lastRain?"MOJADO":"SECO")+(simulated?" MAN":" SENSOR"),rxLinkOk()?"ENLACE OK":"SIN ENLACE",
        String("Rel ")+(relayActive()?"ON ":"OFF ")+stateAge(now-relayStateSinceMs),coreTimer);}}
  delay(1);
}

uint32_t managementSensorRevision(){return 0;}
uint64_t managementSession(){return sessionReady?receiverSession:0;}
void managementRxAction(){}
void requestLink(){ManagementData d{};d.kind=3;managementQueue(d);}
Operational getOperational(){Operational op{};op.role=2;op.prototype=corePrototype;op.display=coreDisplayEnabled;op.uptime=uptimeMs();op.freeHeap=ESP.getFreeHeap();op.rxPackets=rxCount;op.txPackets=coreTxCount;op.errors=authRejects+coreTxErrors;op.ao=lastAO;op.battery=lastBatteryMv;op.doLevel=-1;op.wet=lastRain;op.simulated=simulated;return op;}
bool applyOperational(const Operational &){return false;}

bool managementCanSend(){return !replyPending;}
