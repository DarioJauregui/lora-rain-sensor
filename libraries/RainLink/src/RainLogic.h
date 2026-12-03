#pragma once
#include <stdint.h>
#include <stddef.h>
#include <limits.h>

namespace rain {
enum SensorCommand : uint8_t { MANUAL = 0, MANUAL_WET = 1, MANUAL_DRY = 2, PHYSICAL = 3 };
struct SensorInput {
  bool manual = false, value = false, pending = false;
  uint32_t revision = 0;
  bool wet(bool physical) const { return manual ? value : physical; }
  bool select(uint8_t command, bool prototype, bool physical) {
    if (!prototype || command > PHYSICAL ||
        ((command == MANUAL_WET || command == MANUAL_DRY) && !manual)) return false;
    value = command == MANUAL ? wet(physical) : command == MANUAL_WET;
    manual = command != PHYSICAL;
    ++revision; pending = true;
    return true;
  }
  bool acknowledge(uint32_t sentRevision, bool rejected) {
    if (!pending || sentRevision != revision || rejected) return false;
    pending = false; return true;
  }
};
// Elapsed-state units deliberately differ from the compact countdown units.
inline uint64_t stateAgeValue(uint64_t ms) {
  return ms > 86400000ULL ? ms / 3600000 : ms > 3600000ULL ? ms / 60000 : ms / 1000;
}
inline const char *stateAgeUnit(uint64_t ms) {
  return ms > 86400000ULL ? "h" : ms > 3600000ULL ? "m" : "s";
}
inline bool contactClosed(bool nc,bool coil){return nc?!coil:coil;}
// Módulo activo en LOW: el nivel de reposo es HIGH, y viceversa.
inline bool relayOutputHigh(bool coilEnergized,bool inputActiveLow){return coilEnergized!=inputActiveLow;}
inline int quality(float rssi,float snr,bool fresh,uint32_t confirmed,uint32_t sent){
  if(!fresh)return -1;
  float r=(rssi+125)*100/60, n=(snr+12)*100/22;
  if(r<0)r=0;
  if(r>100)r=100;
  if(n<0)n=0;
  if(n>100)n=100;
  float delivery=sent?100.0f*confirmed/sent:100;if(delivery>100)delivery=100;
  return int(0.35f*r+0.25f*n+0.40f*delivery+0.5f);
}

inline bool decimal(const char *s, uint64_t &v) {
  if (!s || !*s) return false;
  v = 0;
  for (; *s; ++s) {
    if (*s < '0' || *s > '9' || v > (UINT64_MAX - (*s - '0')) / 10) return false;
    v = v * 10 + (*s - '0');
  }
  return true;
}
inline bool duration(uint64_t h, uint64_t m, uint64_t s, uint64_t ms, uint64_t &out) {
  if (m > 59 || s > 59 || ms > 999) return false;
  uint64_t tail = m * 60000 + s * 1000 + ms;
  if (h > (UINT64_MAX - tail) / 3600000) return false;
  out = h * 3600000 + tail;
  return true;
}

struct PendingRain {
  uint32_t id = 0;
  bool pending = false;
  void raise(uint32_t next) { if (!pending && next) { id=next; pending=true; } }
  bool acknowledge(uint32_t received) {
    if (!pending || received!=id) return false;
    pending=false; return true;
  }
};
struct Detector {
  bool wet = false, candidate = false;
  uint64_t since = 0;
  bool sample(uint16_t ao, uint16_t on, uint16_t off, uint64_t now, uint32_t confirmMs) {
    bool next = wet ? ao < off : ao <= on;
    if (next != candidate) { candidate = next; since = now; }
    if (candidate != wet && now - since >= confirmMs) { wet = candidate; return true; }
    return false;
  }
};

enum PulsePolicy : uint8_t { PER_EPISODE = 0, EXTEND_WHILE_WET = 1, REPEAT_WHILE_WET = 2 };
enum LossPolicy : uint8_t { HOLD_OUTPUT = 0, FORCE_ACTIVE = 1, FORCE_INACTIVE = 2 };
inline bool outputCoil(bool maintenance, bool armed, bool haveState, bool lost,
                       uint8_t loss, bool active, bool activeCoil, bool previous) {
  if (maintenance || !armed || !haveState) return false;
  if (lost) {
    if (loss == HOLD_OUTPUT) return previous;
    active = loss == FORCE_ACTIVE;
  }
  return active ? activeCoil : !activeCoil;
}
struct Pulse {
  uint64_t durationMs = 1000, since = 0;
  bool active = false, wasWet = false, restored = false;
  uint8_t policy = PER_EPISODE;
  void observe(bool wet, bool event, uint64_t now) {
    bool edge = wet && !wasWet;
    wasWet = wet;
    if (restored) return;
    if (!active && (edge || event || (wet && policy == REPEAT_WHILE_WET))) {
      active = durationMs != 0; since = now;
    } else if (active && wet && policy == EXTEND_WHILE_WET) since = now;
  }
  void tick(uint64_t now, bool fresh) {
    if (restored) return;
    if (active && now - since >= durationMs) {
      if (fresh && wasWet && policy == EXTEND_WHILE_WET && durationMs) since = now;
      else active = false;
    }
  }
  uint64_t remaining(uint64_t now) const {
    if (!active || restored) return 0;
    uint64_t elapsed = now - since;
    return elapsed >= durationMs ? 0 : durationMs - elapsed;
  }
};

// Minute buckets retain each emission for at least one full hour; no packet-count ceiling.
struct Airtime {
  struct Bucket { uint64_t minute=0; uint32_t ms=0; } buckets[61]{};
  uint32_t used=0;
  void expire(uint64_t now){
    const uint64_t minute=now/60000;
    used=0;
    for(auto &b:buckets){if(b.ms && minute>=b.minute && minute-b.minute>60)b.ms=0;used+=b.ms;}
  }
  uint64_t wait(uint64_t now,uint32_t cost,uint32_t limit=30000){
    expire(now);if(cost>limit)return 3660000;
    if(used+cost<=limit)return 0;
    uint64_t first=UINT64_MAX;
    for(const auto &candidate:buckets){
      if(!candidate.ms)continue;
      uint32_t remaining=used;
      for(const auto &b:buckets)if(b.ms&&b.minute<=candidate.minute)remaining-=b.ms;
      const uint64_t deadline=(candidate.minute+61)*60000;
      if(remaining+cost<=limit&&deadline>now&&deadline-now<first)first=deadline-now;
    }
    return first==UINT64_MAX?3660000:first;
  }
  bool spend(uint64_t now,uint32_t cost,uint32_t limit=30000){
    if(wait(now,cost,limit))return false;
    auto &b=buckets[(now/60000)%61];b.minute=now/60000;b.ms+=cost;used+=cost;return true;
  }
};

struct RelayControl {
  bool enabled=true,follow=true,haveState=false,wet=false,coil=false,test=false,testCoil=false;
  uint8_t loss=HOLD_OUTPUT;
  uint64_t lastState=0,lossMs=60000,testUntil=0,changedAt=0;
  Pulse pulse;
  void observe(bool next,bool event,uint64_t now){
    haveState=true;wet=next;lastState=now;
    pulse.observe(next,event,now);tick(now);
  }
  void tick(uint64_t now,bool maintenance=false){
    if(test&&now>=testUntil)test=false;
    const bool lost=!haveState||now-lastState>lossMs;
    pulse.tick(now,!lost);
    bool next=coil;
    if(maintenance)next=false;
    else if(test)next=testCoil;
    else if(!enabled||!haveState)next=false;
    else if(lost){if(loss!=HOLD_OUTPUT)next=loss==FORCE_ACTIVE;}
    else next=follow?wet:pulse.active;
    if(next!=coil)changedAt=now;
    coil=next;
  }
  void localTest(bool on,uint64_t now){test=true;testCoil=on;testUntil=now+2000;tick(now);}
  bool contactClosed() const {return !coil;}
};

template<typename T,size_t N> struct Queue {
  T values[N]{};size_t head=0,count=0;
  bool push(const T &v){if(count==N)return false;values[(head+count)%N]=v;++count;return true;}
  bool pop(T &v){if(!count)return false;v=values[head];head=(head+1)%N;--count;return true;}
};
}
