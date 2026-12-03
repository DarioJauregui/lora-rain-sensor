#include "RainProtocol.h"
#include <cassert>
#include <iostream>
#include <mbedtls/md.h>
uint8_t PAIR_KEY[32]={1,2,3,4};bool corePaired=true;
#include "auth_functions.h"
int main(){
  for(uint8_t type:{FRAME_HELLO,FRAME_CHALLENGE,FRAME_STATE,FRAME_ACK,FRAME_MAINT,FRAME_CONFIG,(uint8_t)7,(uint8_t)8,FRAME_RESYNC}){
    RainFrame f{};f.magic=PROTOCOL_MAGIC;f.version=PROTOCOL_VERSION;f.type=type;
    f.sender=type%2?TX_ID:RX_ID;f.boot=UINT32_MAX;f.seq=UINT32_MAX;f.session=UINT64_MAX;
    if(type==FRAME_CHALLENGE)f.echo=UINT64_MAX;
    if(type==FRAME_STATE){f.flags=STATE_SIMULATED;f.wet=1;f.ao=4095;f.batteryMv=4200;f.ackSeq=5;f.event=UINT32_MAX;f.echo=UINT32_MAX;}
    if(type==FRAME_ACK){f.flags=ACK_COIL_ON;f.wet=1;f.ackSeq=UINT32_MAX;f.event=UINT32_MAX;f.config=1217;f.pulseMs=UINT64_MAX;f.remainingMs=UINT64_MAX;f.echo=60000;f.peerRssi10=-1250;f.peerSnr10=-75;}
    if(type==FRAME_CONFIG){f.flags=1;f.config=1217;f.pulseMs=UINT64_MAX;f.echo=60000;}
    if(type==7||type==8){f.event=UINT32_MAX;for(unsigned i=0;i<128;++i)f.payload[i]=i;}
    if(type==FRAME_RESYNC){f.ackSeq=123;f.echo=456;}
    signFrame(f);uint8_t wire[216];size_t n=rainwire::encode(f,wire,sizeof(wire));assert(n>0&&n<=216);
    RainFrame decoded{};assert(rainwire::decode(wire,n,decoded)&&validFrame(decoded));assert(memcmp(&f,&decoded,sizeof(f))==0);
    assert(!rainwire::decode(wire,n-1,decoded));
    wire[n-1]^=1;assert(rainwire::decode(wire,n,decoded)&&!validFrame(decoded));
  }
  RainFrame state{};state.magic=PROTOCOL_MAGIC;state.version=PROTOCOL_VERSION;state.type=FRAME_STATE;state.sender=TX_ID;state.boot=1;state.seq=100;state.session=123;state.ao=4095;state.ackSeq=5;
  uint8_t wire[216];size_t n=rainwire::encode(state,wire,sizeof(wire));assert(n<50);
  for(unsigned i=8;i<19;++i)wire[i]=255;
  RainFrame decoded{};assert(!rainwire::decode(wire,n,decoded));
  std::cout<<"Compact protocol: all packet types, maximum values, malformed integers, roundtrip and real HMAC tampering passed\n";
}
