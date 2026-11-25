#ifdef IOTAWATT_HOST_TEST
#include "host_auth_deps.h"             // host unit tests (Firmware/test/shim)
#else
#include "IotaWatt.h"
#include <libb64/cencode.h>
#include "detail/mimetable.h"
#endif
#include "auth.h"

static const char AUTH_HEADER[] PROGMEM = "Authorization";
static bool       authDebug = false;
bool authByDigest = false;             // this request's admin Digest login was verified (local updates, S11)

/*****************************************************************************************************
 * S37: one login decision per request, made before any work and reused by every later check.
 *
 * authDecide() looks at the request's Authorization header once and records who it is: nobody, the
 * user, or the admin (and whether the right password came with an old nonce: B105's stale). auth(level)
 * then only compares that with the level the path needs. The decision is made either by the server's
 * request hook (webServer.cpp, core 3: before any body is read) or, failing that, by the first check
 * of the request. A Digest login can be verified only once per request (a second check would be a
 * replay and fail), which is why every check must reuse the first one's result.
 *
 * The decision belongs to one request: authRequestReset() clears it before each server.handleClient()
 * call (Loop.cpp; both cores serve at most one request per call) and again in the request hook (core 3).
 ****************************************************************************************************/

enum authWho {authWhoNobody, authWhoUser, authWhoAdmin};
static struct {
  bool    decided   = false;
  authWho who       = authWhoNobody;       // whose Digest login was verified
  bool    stale     = false;               // B105: the right password, an old nonce or nc
  bool    localRead = false;               // "Unrestricted LAN access" and the caller is on our subnet
} authRequest;

void authRequestReset(){
  authByDigest = false;
  authRequest.decided = false;
  authRequest.who = authWhoNobody;
  authRequest.stale = false;
  authRequest.localRead = false;
}
#ifdef IOTAWATT_HOST_TEST
static const bool authHostResetHooked = (hostRequestReset = authRequestReset, true);   // server.reset() ends a request
#endif

static const char* authMethodName(HTTPMethod method){       // as the hash has always named them
  switch(method){
    case HTTP_POST:   return "POST";
    case HTTP_PUT:    return "PUT";
    case HTTP_DELETE: return "DELETE";
    default:          return "GET";
  }
}

        // Verify the request's Digest login, if any, and record who it is. Every check of the login
        // happens here, in this order: Digest, the fields present, qop=auth, this path and realm (S26),
        // a known user with a password (S1), the password, then the nonce and nc (B105: a right password
        // with an old nonce is "stale", so the browser retries without asking).

void authDecide(const char* method, const String& path, const String& authorization, uint32_t remoteIP){
  authRequestReset();
  authRequest.decided = true;
  authRequest.localRead = localAccess && ((subnetMask & localIP) == (subnetMask & remoteIP));
  if( ! adminH1 || ! authorization.length()) return;       // no passwords (auth() allows), or no login
  if(authDebug) Serial.printf_P(PSTR("Auth: header %s\n"), authorization.c_str());
  if( ! authorization.startsWith(F("Digest "))) return;

  String authReq = authorization.substring(7);
  String _username = extractParam(authReq, F("username="));
  String _realm    = extractParam(authReq, F("realm="));
  String _nonce    = extractParam(authReq, F("nonce="));
  String _uri      = extractParam(authReq, F("uri="));
  String _response = extractParam(authReq, F("response="));
  String _nc       = extractParam(authReq, F("nc="));
  String _cnonce   = extractParam(authReq, F("cnonce="));
  String _qop      = extractParam(authReq, F("qop="));
  if((!_realm.length()) || (!_nonce.length()) || (!_uri.length()) || (!_response.length()) || (!_cnonce.length())) {
    if(authDebug) Serial.printf_P(PSTR("Auth: required parameters missing.\n"));
    return;
  }

        // S26: qop=auth only (RFC 2617; the server always offers it): then the hash covers nc and cnonce,
        // and a captured response can't be replayed with new nc values. The response must be for this
        // request's path (the uri's part before '?') and this device's realm.

  if( ! _qop.equals("auth")) return;
  String _path = _uri;
  int query = _path.indexOf('?');
  if(query >= 0) _path = _path.substring(0, query);
  if( ! _path.equals(path) || ! _realm.equals(deviceName)) return;

  String _H1;
  authWho who;
  if(_username.equals("admin")){
    _H1 = bin2hex(adminH1, 16);
    who = authWhoAdmin;
  }
  else if(_username.equals("user") && userH1){
    _H1 = bin2hex(userH1, 16);
    who = authWhoUser;
  }
  else {
    return;                             // unknown user, or "user" with no user password set (S1)
  }

  MD5Builder md5;
  md5.begin();
  md5.add(String(method) + ':' + _uri);
  md5.calculate();
  String _H2 = md5.toString();
  md5.begin();
  md5.add(_H1 + ':' + _nonce + ':' + _nc + ':' + _cnonce + F(":auth:") + _H2);
  md5.calculate();
  if(_response != md5.toString()){
    return;                             // wrong password: a plain 401, and the browser asks
  }

  authSession* session = getAuthSession(_nonce.c_str(), _nc.c_str());
  if(! session){
    if(authDebug) Serial.printf_P(PSTR("Auth: no active auth session (stale).\n"));
    authRequest.stale = true;
    return;
  }
  session->lastUsed = UTCtime();
  session->authenticated = true;        // kept over unanswered challenges when sessions run out (S21)
  authRequest.who = who;
}

bool authDecided(){
  return authRequest.decided;
}

        // Is this request allowed at this level? Decides first if nothing has yet (the router's
        // fallback when the hook couldn't). No admin password: everything is open. "Unrestricted LAN
        // access" opens the user level (reads) only, never the admin level (S37). A user login
        // reaches the user level; the admin login both.

bool auth(authLevel level){
  if( ! authRequest.decided){
    authDecide(authMethodName(server.method()), server.uri(), server.header(FPSTR(AUTH_HEADER)),
               (uint32_t)server.client().remoteIP());
  }
  authByDigest = authRequest.who == authWhoAdmin;   // S11: a real admin login, whatever the level asked
  if( ! adminH1 || level == authNone) return true;
  if(level == authUser) return authRequest.localRead || authRequest.who != authWhoNobody;
  return authRequest.who == authWhoAdmin;
}

        // The WWW-Authenticate value for a 401: a new session's nonce, stale=true when the request's
        // password was right but its nonce or nc wasn't (B105).

String authChallenge(){
  char authHeader[128];
  authSession* session = newAuthSession();
  snprintf_P(authHeader, sizeof(authHeader), PSTR("Digest realm=\"%s\",qop=\"auth\",nonce=\"%s\"%s"), deviceName,
             bin2hex(session->nonce,16).c_str(), authRequest.stale ? ",stale=true" : "");
  if(authDebug) Serial.printf_P(PSTR("Auth: challenge %s\n"), authHeader);
  return String(authHeader);
}

void requestAuth() {
  server.sendHeader(String(F("WWW-Authenticate")), authChallenge());
  server.send(401, F("text/html"), F("IoTaWatt-Login"));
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

