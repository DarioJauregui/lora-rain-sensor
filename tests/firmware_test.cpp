#include "support.h"
#include "management_types.h"
std::deque<RainFrame> toTx,toRx;
bool radioAvailable=true,dropAck=false,delayAck=false,dropManagementReplies=false;
RainFrame delayed{};
#define NODE_COMMON(isTx) \
 struct Preferences:MemoryPreferences{Preferences():MemoryPreferences(isTx?"TX":"RX"){} }; \
 bool coreProfileMigrated=false,corePrototype=true,coreDisplayEnabled=true,coreMaintenance=false,corePaired=true,coreRadioReady=true; \
 uint32_t coreTxCount=0,coreTxErrors=0,coreAuthErrors=0;uint64_t coreLastSentMs=0;Device ESP;Radio radio; \
 String coreRole=isTx?"TX":"RX",coreApSsid=isTx?"test-TX":"test-RX"; \
 RainFrame coreManagementReply{};bool coreManagementReplyPending=false; \
 std::vector<std::string> events; \
 void coreLogEvent(const char *e,int32_t=0,uint64_t=UINT64_MAX){events.emplace_back(e);} \
 void recordEvent(const char *e){events.emplace_back(e);} \
 uint64_t coreDutyWaitMs(){return 0;} \
 void coreSaveDevice(){} \
 void onRadioReceive(); \
 void coreQueueManagementReply(const RainFrame &f){coreManagementReply=f;coreManagementReplyPending=true;} \
 int transmitFrame(RainFrame &f,void(*)()){++coreTxCount;coreLastSentMs=clockMs;emit(isTx,f);return 0;} \
 void coreServiceManagementReply(void(*callback)()){if(coreManagementReplyPending){transmitFrame(coreManagementReply,callback);coreManagementReplyPending=false;}} \
 bool readFrame(RainFrame &f){auto &q=isTx?toTx:toRx;if(q.empty())return false;f=q.front();q.pop_front();return true;} \
 bool mgSeal(RainFrame &f,const ManagementData &d){memcpy(f.payload,&d,sizeof(d));return true;} \
 bool mgOpen(const RainFrame &f,ManagementData &d){memcpy(&d,f.payload,sizeof(d));return true;} \
 bool saveAccess(const char*,const char*){return true;} \
 RainFrame newFrame(uint8_t type,uint32_t sender,uint32_t boot,uint32_t seq,uint64_t session=0){RainFrame f{};f.magic=PROTOCOL_MAGIC;f.version=PROTOCOL_VERSION;f.type=type;f.sender=sender;f.boot=boot;f.seq=seq;f.session=session;return f;}
namespace tx {
NODE_COMMON(true)
#include "tx_globals.h"
#include "mg_globals.h"
uint16_t adc=4095;
uint16_t readRain(){return adc;}
void onRadioReceive(){rxInterrupt=true;}
uint64_t managementSession(){return sessionId;}
uint32_t managementSensorRevision(){return sensorInput.revision;}
bool queueState();
void managementRxAction(){queueState();}
void updateSensor(bool immediate=false,bool report=true);
bool managementProcess(const RainFrame &);
bool managementCanSend(){return !pending&&!awaitingAck&&!stateQueue.count;}
#include "tx_functions.h"
#include "mg_functions.h"
}
namespace rx {
NODE_COMMON(false)
#include "rx_globals.h"
#include "mg_globals.h"
void onRadioReceive(){rxInterrupt=true;}
uint64_t managementSession(){return sessionReady?receiverSession:0;}
uint32_t managementSensorRevision(){return 0;}
void managementRxAction(){}
bool managementCanSend(){return !replyPending;}
bool relayActive(){return !coilOn;}
bool managementProcess(const RainFrame &);
void managementObserveState(const RainFrame &);
bool applyOperational(const Operational &){return false;}
#include "rx_functions.h"
#include "mg_functions.h"
}
bool emit(bool sender,RainFrame &f){
  if(!radioAvailable||(!sender&&f.type==8&&dropManagementReplies))return false;
  uint8_t bytes[216];size_t n=rainwire::encode(f,bytes,sizeof(bytes));assert(n&&n<=216);
  RainFrame decoded{};assert(rainwire::decode(bytes,n,decoded));assert(memcmp(&f,&decoded,sizeof(f))==0);
  if(!sender&&f.type==FRAME_ACK){if(dropAck)return false;if(delayAck){delayed=f;return true;}}
  if(sender){toRx.push_back(decoded);rx::rxInterrupt=true;}else{toTx.push_back(decoded);tx::rxInterrupt=true;}
  return true;
}
void step(unsigned duration=1000){
  for(unsigned i=0;i<duration;i+=10){clockMs+=10;
    if(tx::rxInterrupt)tx::processReceived();if(rx::rxInterrupt)rx::processReceived();
    rx::applyControl();rx::serviceRelayLog();rx::serviceReply();tx::serviceRadio();tx::managementTick();rx::managementTick();
  }
}
void settled(){step(1200);assert(!tx::pending&&!tx::stateQueue.count&&!tx::sensorInput.pending);}
int main(){
  tx::senderBoot=123;tx::helloNonce=987;rx::ownBoot=456;
  tx::managementOwnBoot=123;rx::managementOwnBoot=456;
  tx::managementApplyTest=tx::applyManualSelection;rx::managementRelayTest=rx::localRelayTest;rx::managementReceiverConfig=rx::managedReceiverConfig;tx::managementReceiverResult=tx::receiverConfigResult;
  rx::applyControl();assert(pins[5]==LOW&&rx::relayActive());
  // Two physical transitions between main-loop iterations retain their own timestamps.
  rx::setPhysicalCoil(true);rx::setPhysicalCoil(false);assert(rx::relayEvents.count==2);
  rx::serviceRelayLog();assert(!rx::relayEvents.count&&!rx::relayLogOverflows);
  step();assert(tx::sessionId&&rx::sessionReady&&rx::haveState&&!rx::coilOn);
  assert(tx::applyManualSelection(rain::MANUAL_WET));settled();assert(pins[5]==HIGH&&rx::coilOn&&!rx::relayActive());
  assert(tx::applyManualSelection(rain::MANUAL_DRY));settled();assert(pins[5]==LOW&&!rx::coilOn&&rx::relayActive());
  // Every accepted transition is delivered in order, even while the first frame awaits ACK.
  for(int i=0;i<12;++i)assert(tx::applyManualSelection(i%2?rain::MANUAL_DRY:rain::MANUAL_WET));
  step(7000);assert(!tx::pending&&!tx::stateQueue.count&&!rx::coilOn);
  delayAck=true;assert(tx::applyManualSelection(rain::MANUAL_WET));step(2600);
  assert(tx::pending&&!tx::awaitingAck);delayAck=false;toTx.push_back(delayed);tx::rxInterrupt=true;
  tx::processReceived();assert(!tx::pending); // ACK between timeout and retransmission is accepted.
  assert(tx::applyManualSelection(rain::MANUAL_DRY));settled();
  radioAvailable=false;assert(tx::applyManualSelection(rain::MANUAL_WET));step(30000);
  assert(tx::pending);radioAvailable=true;step(10000);assert(rx::coilOn&&!tx::pending);
  // A receiver reboot loses its session, not the sender's pending state.
  rx::sessionReady=false;rx::haveState=false;rx::control.tick(clockMs);rx::setPhysicalCoil(false);
  assert(tx::applyManualSelection(rain::MANUAL_DRY));step(2000);assert(!rx::coilOn&&!tx::pending&&tx::sessionId);
  // Remote manual command: execute real management dispatcher on both nodes.
  ManagementData command{};command.kind=4;command.bytes[0]=rain::MANUAL_WET;
  assert(rx::managementQueue(command));step(2500);assert(!rx::mgWaiting&&rx::mgState=="Aplicada"&&rx::coilOn);
  // Sensor settings travel through the real remote dispatcher and survive reload.
  command={};command.kind=1;auto op=tx::getOperational();op.sampleMs=80;op.on=3400;
  memcpy(command.bytes,&op,sizeof(op));assert(rx::managementQueue(command));step(2500);
  assert(rx::mgState=="Aplicada"&&tx::testSampleMs==80&&tx::rainOnThreshold==3400);
  // RX configuration is administration: it never occupies the state/ACK slot.
  uint32_t targetConfig=rx::configWord()&~1024UL;
  assert(tx::managementQueueReceiver(targetConfig,25,60000));tx::configPending=true;
  step(1200);assert(!tx::configPending&&tx::commandResult=="Confirmada"&&!rx::control.follow&&rx::pulse.durationMs==25);
  assert(tx::managementQueueReceiver(targetConfig|1024,25,60000));tx::configPending=true;step(1200);assert(rx::control.follow);
  // With the configuration reply lost, fresh sensor states still take priority.
  dropManagementReplies=true;
  assert(tx::managementQueueReceiver(targetConfig|1024,30,60000));tx::configPending=true;
  assert(tx::applyManualSelection(rain::MANUAL_DRY));step(1000);assert(!rx::coilOn&&!tx::sensorInput.pending&&tx::mgWaiting);
  assert(tx::applyManualSelection(rain::MANUAL_WET));step(1000);assert(rx::coilOn&&!tx::sensorInput.pending&&tx::mgWaiting);
  dropManagementReplies=false;step(6000);assert(!tx::mgWaiting&&!tx::configPending);
  // Local relay test is independent of radio and restores the current automatic state.
  radioAvailable=false;assert(rx::localRelayTest(false));assert(pins[5]==LOW);step(2100);assert(pins[5]==HIGH);radioAvailable=true;
  auto word=rx::configWord();assert(rx::configureReceiver(word,2500,60000,false));
  rx::control={};rx::loadSettings();assert(rx::control.follow&&rx::pulse.durationMs==2500&&rx::control.enabled);
  assert(tx::saveSensorMode());tx::sensorInput={};tx::loadSettings();assert(tx::sensorInput.manual&&tx::sensorInput.value&&tx::testSampleMs==80);
  failWrite=true;assert(!rx::configureReceiver(word,123,60000,false));failWrite=false;assert(rx::pulse.durationMs==2500);
  // Long running link: 20,000 polling cycles with no session/queue exhaustion.
  step(7200000);assert(tx::sessionId&&rx::sessionReady&&!tx::stateQueue.count);
  std::cout<<"Actual firmware integration: boot, relay GPIO/NC, ordered states, late ACK, loss, reboot, remote commands, persistence and local test passed\n";
}
