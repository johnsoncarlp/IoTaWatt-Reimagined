// Host stand-in for IotaWatt.h: just enough to compile auth.cpp, CSVquery.cpp, IotaLog.cpp and
// IotaScript.cpp on a PC. run_host_tests.sh copies it into test/gen with those files, so their
// #include "IotaWatt.h" finds this one. Helpers that come from utilities.cpp are copied as they are there.
#pragma once
#include "Arduino.h"
#include <algorithm>
#ifndef pgm_read_byte
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#endif
#define pgm_read_byte_near(p) (*(const uint8_t*)(p))
#ifndef strcmp_P
#define strcmp_P strcmp
#endif
#ifndef strlen_P
#define strlen_P strlen
#endif
#ifndef memcpy_P
#define memcpy_P memcpy
#endif
typedef uint32_t uint32;
template<class A, class B> inline auto max(A a, B b) -> decltype(a + b) { return a > b ? a : b; }
template<class A, class B> inline auto min(A a, B b) -> decltype(a + b) { return a < b ? a : b; }
struct HostESP { uint32_t getFreeHeap() { return 30000; } void wdtFeed() {} void restart() {} uint32_t getChipId() { return 1; } };
inline HostESP ESP;
#define LED_DUMPING_LOG 0
template<class... A> inline void setLedCycle(A...) {}
#include "host_md5.h"
#include "SD.h"
#include <map>
#include <string>
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef PSTR
#define PSTR(s) (s)
#endif
#ifndef FPSTR
#define FPSTR(p) (reinterpret_cast<const __FlashStringHelper*>(p))
#endif
#ifndef F
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(s))
#endif
#define snprintf_P snprintf
#define strcpy_P strcpy
#ifndef MAX
#define MAX(a,b) ((a>b)?a:b)
#endif
#ifndef MIN
#define MIN(a,b) ((a<b)?a:b)
#endif
#define trace(...) do{}while(0)
#define IOTA_AUTH_PATH "/iotawatt/auth.txt"
inline uint32_t hostRandom(){ static uint32_t x = 0x1234567; x = x * 1103515245u + 12345u; return x; }
#define RANDOM_REG32 hostRandom()
struct IPAddress {
  uint32_t v = 0;
  IPAddress() {}
  IPAddress(uint32_t x) : v(x) {}
  IPAddress(int a, int b, int c, int d) : v(a | b << 8 | c << 16 | (uint32_t)d << 24) {}
  operator uint32_t() const { return v; }
};
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_HEAD, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_OPTIONS };
struct HostClient { IPAddress ip = IPAddress(192, 168, 1, 10); IPAddress remoteIP() { return ip; } };
struct BobServer {
  std::map<std::string, std::string> reqHeaders, sentHeaders;
  std::string _uri = "/"; HTTPMethod _method = HTTP_GET; HostClient _client; int lastCode = 0;
  void reset() { reqHeaders.clear(); sentHeaders.clear(); _uri = "/"; _method = HTTP_GET; _client = HostClient(); lastCode = 0; }
  HostClient& client() { return _client; }
  String uri() { return String(_uri.c_str()); }
  HTTPMethod method() { return _method; }
  bool hasHeader(const char* n) { return reqHeaders.count(n); }
  bool hasHeader(const __FlashStringHelper* n) { return hasHeader(reinterpret_cast<const char*>(n)); }
  String header(const char* n) { auto it = reqHeaders.find(n); return it == reqHeaders.end() ? String() : String(it->second.c_str()); }
  String header(const __FlashStringHelper* n) { return header(reinterpret_cast<const char*>(n)); }
  void sendHeader(const String& n, const String& v, bool = false) { sentHeaders[n.c_str()] = v.c_str(); }
  template<class A, class B> void send(int code, A, B) { lastCode = code; }
  std::map<std::string, std::string> args;
  bool hasArg(const char* k) { return args.count(k); }
  bool hasArg(const String& k) { return hasArg(k.c_str()); }
  bool hasArg(const __FlashStringHelper* k) { return hasArg(reinterpret_cast<const char*>(k)); }
  String arg(const char* k) { auto it = args.find(k); return it == args.end() ? String() : String(it->second.c_str()); }
  String arg(const String& k) { return arg(k.c_str()); }
  String arg(const __FlashStringHelper* k) { return arg(reinterpret_cast<const char*>(k)); }
};
inline BobServer server;
struct HostSerial { template<class... A> void printf_P(A...) {} template<class... A> void printf(A...) {} template<class A> void println(A) {} };
inline HostSerial Serial;
inline uint32_t hostUTC = 1800000000;
inline uint32_t UTCtime() { return hostUTC; }
template<class... A> inline void log(A...) {}
inline char* deviceName = nullptr;
inline uint32_t subnetMask = 0, localIP = 0;
inline uint8_t* adminH1 = nullptr;
inline uint8_t* userH1 = nullptr;
struct authSession;
inline authSession* authSessions = nullptr;
inline bool localAccess = false;
inline const char hexcodes_P[] = "0123456789abcdef";
// Bob's utilities.cpp versions, as they are in his tree.
inline String bin2hex(const uint8_t* in, size_t len){ String out; for(size_t i = 0; i < len; i++){ out += hexcodes_P[*in >> 4]; out += hexcodes_P[*in++ & 0x0f]; } return out; }
inline void hex2bin(uint8_t* out, const char* in, size_t len){ String h(hexcodes_P); for(size_t i = 0; i < len; i++) out[i] = h.indexOf(in[i*2]) * 16 + h.indexOf(in[i*2+1]); }
inline char* charstar(const char* s){ char* r = new char[strlen(s) + 1]; strcpy(r, s); return r; }
