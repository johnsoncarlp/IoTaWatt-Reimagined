// Host stand-ins for CSVquery (/query): the IotaLog, IotaInputChannel, IotaScript, integrator and simSolar
// headers (IotaWatt.h includes them on the device), the log and channel globals, time without a time
// zone, and logReadKey() on the current log. Integrations and simulated solar aren't used by the tests.
#pragma once
#include <ArduinoJson.h>
#include "host_xbuf.h"
#include "IotaLog.h"
#include "IotaInputChannel.h"
#include "IotaScript.h"
#include "integrator.h"
#include "simSolar.h"
inline int strcmp_ci(const char* str1, const char* str2){         // Bob's utilities.cpp
  const char* char1 = str1; const char* char2 = str2;
  while(*char1 || *char2){
    if(*(char1++) != *(char2++)){
      if(toupper(*(char1-1)) > toupper(*(char2-1))) return +1;
      if(toupper(*(char1-1)) < toupper(*(char2-1))) return -1;
    }
  }
  return 0;
}
inline simSolar* simsolar = nullptr;
inline double simSolar::energy(long, long) { return 0; }   // not used by these tests
inline double simSolar::power(long) { return 0; }
struct DateTime { DateTime(uint32_t) {} int month(){return 1;} int day(){return 1;} int year(){return 2026;} int hour(){return 0;} int minute(){return 0;} int second(){return 0;} };
template<class... A> inline void endLedCycle(A...) {}
// integrator methods IotaScript references; integrations aren't used by these tests.
inline integrator::~integrator() {}
inline bool integrator::config(Script*) { return true; }
inline double integrator::run(IotaLogRecord*, IotaLogRecord*, units, char) { return 0; }
inline IotaLog* integrator::get_log() { return nullptr; }
inline void integrator::end() {}
inline bool integrator::isSynchronized() { return true; }
inline IotaLog Current_log(256, 5, 365, 24);
inline IotaLog History_log(256, 60, 3652, 24);
inline IotaInputChannel** inputChannel = nullptr;
inline uint8_t maxInputs = 0;
inline ScriptSet* outputs = nullptr;
inline ScriptSet* integrations = nullptr;
inline int32_t localTimeDiff = 0;
inline uint32_t timeRefNTP = 0, timeRefMs = 0;
inline uint32_t localTime() { return hostUTC; }
inline uint32_t localTime(uint32_t t) { return t; }
inline uint32_t UTCtime(uint32_t local) { return local; }   // no time zone in these tests
inline uint32_t UTC2Local(uint32_t t) { return t; }
inline uint32_t Local2UTC(uint32_t t) { return t; }
#include "CSVquery.h"
inline uint32_t logReadKey(IotaLogRecord* r) { return Current_log.readKey(r); }
inline void bobQuerySetup(){
  maxInputs = 2;
  inputChannel = new IotaInputChannel*[2];
  for(int i = 0; i < 2; i++){ inputChannel[i] = new IotaInputChannel(i); inputChannel[i]->active(true); }
  inputChannel[0]->_name = charstar("Volts"); inputChannel[0]->_type = channelTypeVoltage;
  inputChannel[1]->_name = charstar("Main");  inputChannel[1]->_type = channelTypePower; inputChannel[1]->_vchannel = 0;
  outputs = new ScriptSet();
}
