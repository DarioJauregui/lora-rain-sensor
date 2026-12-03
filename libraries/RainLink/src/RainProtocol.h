#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
static const uint32_t PROTOCOL_MAGIC = 0x52414E39UL;
static const uint8_t PROTOCOL_VERSION = 5;
static const uint32_t TX_ID = 0x54583031UL;
static const uint32_t RX_ID = 0x52583031UL;
static const uint8_t FRAME_HELLO = 1;
static const uint8_t FRAME_CHALLENGE = 2;
static const uint8_t FRAME_STATE = 3;
static const uint8_t FRAME_ACK = 4;
static const uint8_t FRAME_MAINT = 5;
static const uint8_t FRAME_CONFIG = 6;
static const uint8_t FRAME_RESYNC = 9;
static const uint8_t ACK_STORAGE_ERROR = 0x01;
static const uint8_t ACK_COIL_ON = 0x04;
static const uint8_t ACK_ACTIVE = 0x08;
static const uint8_t ACK_MAINTENANCE = 0x10;
static const uint8_t ACK_CONFIG = 0x20;
static const uint8_t ACK_REJECTED = 0x40;
static const uint8_t STATE_SIMULATED = 0x10;
static const uint8_t ACK_RELAY_ARMED = 0x02;

// Authenticated point-to-point frames; weather data is NOT encrypted.
struct __attribute__((packed)) RainFrame {
  uint32_t magic;
  uint8_t version;
  uint8_t type;
  uint8_t wet;
  uint8_t flags;
  uint32_t sender;
  uint32_t boot;
  uint32_t seq;
  uint64_t session;
  uint16_t ao;
  uint16_t batteryMv;
  uint32_t ackSeq;
  uint32_t event;
  uint64_t echo;
  uint64_t pulseMs;
  uint64_t remainingMs;
  uint32_t config;
  int16_t peerRssi10;
  int16_t peerSnr10;
  uint8_t payload[128];
  uint8_t tag[16];
};
static_assert(sizeof(RainFrame) == 216, "Protocol layout changed");


namespace rainwire {
struct Writer {
  uint8_t *p;size_t size=0,capacity;bool ok=true;
  void byte(uint8_t v){if(size>=capacity){ok=false;return;}p[size++]=v;}
  void fixed(uint64_t v,size_t n){while(n--){byte(v&255);v>>=8;}}
  void number(uint64_t v){do{uint8_t b=v&127;v>>=7;byte(b|(v?128:0));}while(v);}
  void raw(const uint8_t *v,size_t n){while(n--)byte(*v++);}
};
struct Reader {
  const uint8_t *p;size_t size,pos=0;bool ok=true;
  uint8_t byte(){if(pos>=size){ok=false;return 0;}return p[pos++];}
  uint64_t fixed(size_t n){uint64_t v=0;for(size_t i=0;i<n;++i)v|=(uint64_t)byte()<<(8*i);return v;}
  uint64_t number(){uint64_t v=0;for(unsigned shift=0;shift<70;shift+=7){uint8_t b=byte();if(shift==63&&(b&254)){ok=false;return 0;}v|=(uint64_t)(b&127)<<shift;if(!(b&128))return v;}ok=false;return 0;}
  uint32_t number32(){uint64_t v=number();if(v>UINT32_MAX)ok=false;return (uint32_t)v;}
  void raw(uint8_t *v,size_t n){while(n--)*v++=byte();}
};
inline size_t encode(const RainFrame &f,uint8_t *out,size_t capacity){
  Writer w{out,0,capacity,true};
  w.fixed(PROTOCOL_MAGIC&65535,2);w.byte(PROTOCOL_VERSION);w.byte(f.type|(f.sender==RX_ID?128:0));
  w.fixed(f.boot,4);w.number(f.seq);w.fixed(f.session,8);
  switch(f.type){
    case FRAME_HELLO:case FRAME_MAINT:break;
    case FRAME_CHALLENGE:w.fixed(f.echo,8);break;
    case FRAME_STATE:w.byte(f.flags);w.byte(f.wet);w.fixed(f.ao,2);w.fixed(f.batteryMv,2);w.number(f.ackSeq);w.number(f.event);w.number(f.echo);break;
    case FRAME_ACK:w.byte(f.flags);w.byte(f.wet);w.number(f.ackSeq);w.number(f.event);w.number(f.config);w.number(f.pulseMs);w.number(f.remainingMs);w.number(f.echo);w.fixed((uint16_t)f.peerRssi10,2);w.fixed((uint16_t)f.peerSnr10,2);break;
    case FRAME_RESYNC:w.number(f.ackSeq);w.number(f.echo);break;
    case FRAME_CONFIG:w.byte(f.flags);w.number(f.config);w.number(f.pulseMs);w.number(f.echo);break;
    case 7:case 8:w.number(f.event);w.raw(f.payload,sizeof(f.payload));break;
    default:return 0;
  }
  w.raw(f.tag,sizeof(f.tag));return w.ok?w.size:0;
}
inline bool decode(const uint8_t *wire,size_t size,RainFrame &f){
  if(size<33||size>216)return false;
  Reader r{wire,size,0,true};memset(&f,0,sizeof(f));
  if(r.fixed(2)!=(PROTOCOL_MAGIC&65535)||r.byte()!=PROTOCOL_VERSION)return false;
  f.magic=PROTOCOL_MAGIC;f.version=PROTOCOL_VERSION;uint8_t type=r.byte();f.type=type&127;f.sender=type&128?RX_ID:TX_ID;
  f.boot=r.fixed(4);f.seq=r.number32();f.session=r.fixed(8);
  switch(f.type){
    case FRAME_HELLO:case FRAME_MAINT:break;
    case FRAME_CHALLENGE:f.echo=r.fixed(8);break;
    case FRAME_STATE:f.flags=r.byte();f.wet=r.byte();f.ao=r.fixed(2);f.batteryMv=r.fixed(2);f.ackSeq=r.number32();f.event=r.number32();f.echo=r.number();break;
    case FRAME_ACK:f.flags=r.byte();f.wet=r.byte();f.ackSeq=r.number32();f.event=r.number32();f.config=r.number32();f.pulseMs=r.number();f.remainingMs=r.number();f.echo=r.number();f.peerRssi10=(int16_t)r.fixed(2);f.peerSnr10=(int16_t)r.fixed(2);break;
    case FRAME_RESYNC:f.ackSeq=r.number32();f.echo=r.number();break;
    case FRAME_CONFIG:f.flags=r.byte();f.config=r.number32();f.pulseMs=r.number();f.echo=r.number();break;
    case 7:case 8:f.event=r.number32();r.raw(f.payload,sizeof(f.payload));break;
    default:return false;
  }
  r.raw(f.tag,sizeof(f.tag));return r.ok&&r.pos==size&&f.wet<=1;
}
}
