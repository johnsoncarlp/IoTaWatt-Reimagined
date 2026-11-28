#ifdef IOTAWATT_HOST_TEST
#include "host_auth_deps.h"             // host unit tests (Firmware/test/shim)
#else
#include "IotaWatt.h"
#include <libb64/cencode.h>
#include "detail/mimetable.h"
#endif
#include "auth.h"

// #ifndef CORE_3_0  
static const char AUTH_HEADER[] PROGMEM = "Authorization";
// static const char qop_auth[] PROGMEM = "qop=auth";
// static const char WWW_Authenticate[] PROGMEM = "WWW-Authenticate";
static const char qop_authquote[] PROGMEM = "qop=\"auth\"";
// #endif
static bool       authDebug = false;
static bool       authStale = false;   // B105: the last login was right but its nonce or nc wasn't

bool auth(authLevel level){

  if(authDebug) Serial.printf_P(PSTR("\nAuth: authenticate %s, authcount %d\n"), level==authAdmin ? "admin" : "user", authCount());
  authStale = false;

        // If no passwords or authorization not required, return true

  uint32_t remoteIP = server.client().remoteIP();
  uint32_t localSubnet = subnetMask & localIP;
  uint32_t remoteSubnet = subnetMask & remoteIP;
  if(localAccess && (localSubnet == remoteSubnet)){
    return true;
  }

  if(!adminH1 || level == authNone){
    return true;
  }

        // If no authorization header, return false.

  if( ! server.hasHeader(FPSTR(AUTH_HEADER))){
    if(authDebug) Serial.printf_P(PSTR("Auth: no authorization Header."));
    return false;
  }

        // Authorization is required and there is an authorization header.

  String authReq = server.header(FPSTR(AUTH_HEADER));
  //authReq.toLowerCase();
  if(authDebug) Serial.printf_P(PSTR("Auth: header %s\n"),authReq.c_str());

        // If authorization is not digest, return false;

  if( ! authReq.startsWith(F("Digest"))) {
    if(authDebug) Serial.printf_P(PSTR("Auth: not digest.\r"));
    return false;
  }

  authReq = authReq.substring(7);
        
        // extract required parameters for RFC 2069 simpler Digest

  String _username = extractParam(authReq, F("username="));
  String _realm    = extractParam(authReq, F("realm="));
  String _nonce    = extractParam(authReq, F("nonce="));
  String _uri      = extractParam(authReq, F("uri="));
  String _response = extractParam(authReq, F("response="));
  String _nc       = extractParam(authReq, F("nc="));
  String _cnonce   = extractParam(authReq, F("cnonce="));
  String _qop      = extractParam(authReq, F("qop="));

        // Validate required parameters present

  if((!_realm.length()) || (!_nonce.length()) || (!_uri.length()) || (!_response.length()) || (!_cnonce.length())) {
    if(authDebug) Serial.printf_P(PSTR("Auth: required parameters missing.\n"));
    return false;
  }

        // S26: qop=auth only (RFC 2617; the server always offers it): then the hash covers nc and cnonce,
        // and a captured response can't be replayed with new nc values. The response must be for this
        // request's path (the uri's part before '?', as server.uri()) and this device's realm.

  if( ! _qop.equals("auth")) return false;
  String _path = _uri;
  int query = _path.indexOf('?');
  if(query >= 0) _path = _path.substring(0, query);
  if( ! _path.equals(server.uri()) || ! _realm.equals(deviceName)) return false;

        // If admin level required, validate auth is for admin.

  if(level == authAdmin && (!_username.equals("admin"))){
      if(authDebug) Serial.printf_P(PSTR("Auth: admin level required.\n"));
      return false;
  }

        // Get H1 for specified password

  String _H1;
  if(_username.equals("admin")){
      _H1 = bin2hex(adminH1, 16);
  }
  else if(_username.equals("user") && userH1){
      _H1 = bin2hex(userH1, 16);
  }
  else {
      return false;                     // unknown user, or "user" with no user password set
  }

        // Check the digest 
        
  MD5Builder md5;
  md5.begin();
  if(server.method() == HTTP_GET){
    md5.add(String(F("GET:")) + _uri);
  }else if(server.method() == HTTP_POST){
    md5.add(String(F("POST:")) + _uri);
  }else if(server.method() == HTTP_PUT){
    md5.add(String(F("PUT:")) + _uri);
  }else if(server.method() == HTTP_DELETE){
    md5.add(String(F("DELETE:")) + _uri);
  }else{
    md5.add(String(F("GET:")) + _uri);
  }
  md5.calculate();
  String _H2 = md5.toString(); 

        // complete the digest depending on qop specification.
  
  md5.begin();
  if(_qop.equals("auth")){
    md5.add(_H1 + ':' + _nonce + ':' + _nc + ':' + _cnonce + F(":auth:") + _H2);
  } else {
    md5.add(_H1 + ':' + _nonce + ':' + _H2);
  }

        // Calculate authorized response
  
  md5.calculate();
  String _responsecheck = md5.toString();

        // If authorized response matches caller response,
        // authorize return true
        // Otherwise return false

  if(_response != _responsecheck){
    return false;                       // wrong password: a plain 401, and the browser asks
  }

        // The password is right. See if there is an active session for this nonce and nc.
        // B105: if not (the device restarted, the session expired, or the request arrived out of
        // order), the 401 says stale=true and the browser retries with the new nonce without asking.

  authSession* session = getAuthSession(_nonce.c_str(), _nc.c_str());
  if(! session){
      if(authDebug) Serial.printf_P(PSTR("Auth: no active auth session (stale).\n"));
      authStale = true;
      return false;
  }
  if(authDebug){
    Serial.printf_P(PSTR("Auth: active session nonce=%s, nc=%d, lastUsed=%d\n"), bin2hex(session->nonce,16).c_str(), session->nc[3], session->lastUsed);
  }
  session->lastUsed = UTCtime();
  session->authenticated = true;        // kept over unanswered challenges when sessions run out (S21)
  return true;
}

        // Setup session and send 401 Request Authorization.

void requestAuth() {
  char authHeader[128];
  authSession* auth = newAuthSession();
  String _deviceString = deviceName;
  //_deviceString.toLowerCase();
  snprintf_P(authHeader, sizeof(authHeader), PSTR("Digest realm=\"%s\",qop=\"auth\",nonce=\"%s\"%s"), _deviceString.c_str(),
             bin2hex(auth->nonce,16).c_str(), authStale ? ",stale=true" : "");
  authStale = false;
  server.sendHeader(String(PSTR("WWW-Authenticate")), authHeader);
  server.send(401, F("text/html"), F("IoTaWatt-Login"));
  if(authDebug) Serial.printf_P(PSTR("Auth: requestAuth %s\n"),authHeader);
}

        // extract a parameter from authorization header String

String extractParam(String& authReq, const String& param, const char delimit){
  int _begin = authReq.indexOf(param);
  if (_begin == -1) return "";
  _begin = _begin + param.length();
  char delim = authReq[_begin];
  if(delim == '\"'){
    _begin++;
  } else {
    delim = ',';
  }
  int _end = authReq.indexOf(delim, _begin);
  if(_end == -1 && delim == ','){
    _end = authReq.length();
  }  
  String result = authReq.substring(_begin, _end);
  return result;
}

        // Create a new authorization session

#define AUTH_SESSIONS_MAX 8                 // each challenge allocates one: bound them

authSession* newAuthSession(){
  purgeAuthSessions();
  if(authCount() >= AUTH_SESSIONS_MAX){             // reuse the least recently used one, preferring
    authSession* oldest = nullptr;                    // a challenge nobody answered (S21: a flood of new
    for(authSession* s = authSessions; s; s = s->next){   // challenges mustn't log everyone out)
      if( ! oldest || (oldest->authenticated && ! s->authenticated) ||
          (oldest->authenticated == s->authenticated && s->lastUsed < oldest->lastUsed)) oldest = s;
    }
    oldest->authenticated = false;
    oldest->IP = server.client().remoteIP();
    oldest->lastUsed = UTCtime();
    memset(oldest->nc, 0, sizeof(oldest->nc));
    getNonce(oldest->nonce);
    return oldest;
  }
  authSession* session = (authSession*) &authSessions;
  while(session->next){
      // if(session->next->IP == server.client().remoteIP() && 
      //     session->next->nc[3] == 0 ){
      //     authSession* oldSession = session->next;
      //     session->next = oldSession->next;
      //     delete oldSession;
      // } else {
          session = session->next;
      // }
  }
  session->next = new authSession;
  session = session->next;
  session->IP = server.client().remoteIP();
  session->lastUsed = UTCtime();
  getNonce(session->nonce);
    return session;
}

        // Get existing authorization session if it exists.
        // Note: Several browsers, while sending unique nc with each auth header,
        // do not always send in increasing order.  Observed issue with Firefox and
        // Chrome. Seems to be caused by requests arriving in different order than
        // created. By keeping last 4 nc, we allow an auth whose nonce is greater
        // than the oldest of the last 4 and not equal to any of the last 4.

authSession* getAuthSession(const char* nonce, const char* nc){
    if(!authSessions || strlen(nonce) != 32 || strlen(nc) == 0) return nullptr;
    purgeAuthSessions();
    uint8_t _nonce[16];
    uint32_t _nc;
    hex2bin(_nonce, nonce, 16);
    _nc = strtol(nc, nullptr, 16);
    authSession* session = authSessions;
    while(session){
        if(memcmp(session->nonce, _nonce, 16) == 0 && _nc > session->nc[0]){
          if(_nc == session->nc[1] || _nc == session->nc[2] || _nc == session->nc[3]){
            return nullptr;
          }
          session->nc[0] = session->nc[1];
          session->nc[1] = session->nc[2];
          session->nc[2] = session->nc[3];
          session->nc[3] = _nc;
          return session;
        }
        session = session->next;
    }
    return nullptr;
}

void  purgeAuthSessions(){
    authSession* session = (authSession*)&authSessions;
    while(session->next){
        if((session->next->lastUsed + 600) < UTCtime()){
            authSession* expSession = session->next;
            session->next = expSession->next;
            delete expSession;
        } else {
            session = session->next;
        }
    }
}

void  getNonce(uint8_t* nonce){
    uint32_t* word = (uint32_t*)nonce;
    word[0] = RANDOM_REG32;
    word[1] = RANDOM_REG32;
    word[2] = RANDOM_REG32;
    word[3] = RANDOM_REG32;
}  

String calcH1(const char* username, const char* realm, const char* password){
  MD5Builder md5;
  md5.begin();
  md5.add(username);
  md5.add(":");
  md5.add(realm);
  md5.add(":");
  md5.add(password);
  md5.calculate();
  return md5.toString();
}

static const char authFilePath[] PROGMEM = "/IoTaWatt/auth.txt";

// B144: the device name at the time the passwords were set. It is the Digest realm, so the hashes only
// match a device with that name; saved with them, the boot can keep the name a configuration copied
// onto the SD card would otherwise change (which locked every login out).
char* authRealm = nullptr;

bool  authSavePwds(){
  String pwdsFilePath(FPSTR(authFilePath));
  SD.remove(pwdsFilePath.c_str()); 
  if( ! adminH1){    
    return true;
  }
  File pwdsFile = SD.open(pwdsFilePath.c_str(), FILE_WRITE);
  if( ! pwdsFile){
    return false;
  }
  pwdsFile.printf("realm:%s\n", deviceName ? deviceName : "");     // B144: read back before the config
  pwdsFile.write(bin2hex(adminH1,16).c_str());
  if(userH1){
    pwdsFile.write(bin2hex(userH1,16).c_str());
  }
  if(localAccess){
    pwdsFile.write(1);
  }
  pwdsFile.close();
  return true; 
}

void authLoadPwds(){
  delete[] adminH1;
  adminH1 = nullptr;
  delete[] userH1;
  userH1 = nullptr;
  delete[] authRealm;
  authRealm = nullptr;
  localAccess = false;
  String pwdsFilePath(FPSTR(authFilePath));
  File pwdsFile = SD.open(pwdsFilePath.c_str(), FILE_READ);
  if( ! pwdsFile){
    return;
  }
  String contents = pwdsFile.readString();
  pwdsFile.close();
  if(contents.startsWith(F("realm:"))){                  // B144; older files have no line and no realm
    int end = contents.indexOf('\n');
    authRealm = charstar(contents.substring(6, end < 0 ? contents.length() : end).c_str());
    contents = end < 0 ? String("") : contents.substring(end + 1);
  }
  if(contents.length() >= 32){                           // admin H1, then optionally user H1, then 0x01
    adminH1 = new uint8_t[16];
    hex2bin(adminH1, contents.c_str(), 16);
    int at = 32;
    if(contents.length() >= 64 && (contents.length() == 64 || contents.length() == 65)){   // hex, not 0x01
      userH1 = new uint8_t[16];
      hex2bin(userH1, contents.c_str() + at, 16);
      at += 32;
    }
    if(contents.length() > (unsigned)at && contents[at] == 1){
      localAccess = true;
    }
  }
}

int     authCount(){
  int count = 0;
  authSession* session = (authSession*)&authSessions;
  while(session->next){
    count++;
    session = session->next;
  }
  return count;     
}

