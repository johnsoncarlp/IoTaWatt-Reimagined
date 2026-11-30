// PRIVATE (never on the public fork until the S* fixes are published): Digest login (auth.cpp) with a
// real MD5. S26: a login must use qop=auth (nc and cnonce in the hash) and be for this request's path
// and this device's realm. S21: logged-in sessions aren't evicted by a flood of new challenges.
// S1: no "user" login without a user password. B105: a right login with an old nonce gets stale=true. Home Assistant's client (httpx DigestAuth: qop=auth,
// uri with the query) keeps working.
#include <unity.h>
#include "host_auth_deps.h"
#include "IotaLog.cpp"
#include "timeRules.cpp"
#include "utilities.cpp"
#include "xurl.cpp"
#include "splitstr.cpp"
#include "auth.cpp"

static String md5(const String& s){ MD5Builder m; m.begin(); m.add(s); m.calculate(); return m.toString(); }

static String challenge(){                                    // a 401 with a new nonce, as a client sees it
  server.reset();
  requestAuth();
  std::string h = server.sentHeaders["WWW-Authenticate"];
  size_t a = h.find("nonce=\"") + 7;
  return String(h.substr(a, 32).c_str());
}

struct Login { const char* user = "admin"; const char* pwd = "secret"; const char* method = "GET";
               const char* uri = "/status?wifi=yes"; const char* path = "/status"; const char* realm = nullptr;
               bool qop = true; int nc = 1; };

static bool login(const String& nonce, const Login& l, authLevel level = authAdmin){
  String realm = l.realm ? l.realm : deviceName;
  String h1 = md5(String(l.user) + ":" + realm + ":" + l.pwd);
  String h2 = md5(String(l.method) + ":" + l.uri);
  char nc[9]; snprintf(nc, sizeof nc, "%08x", l.nc);
  String cnonce = "0a4f113b";
  String response = l.qop ? md5(h1 + ":" + nonce + ":" + nc + ":" + cnonce + ":auth:" + h2) : md5(h1 + ":" + nonce + ":" + h2);
  String hdr = String("Digest username=\"") + l.user + "\", realm=\"" + realm + "\", nonce=\"" + nonce + "\", uri=\"" + l.uri +
               "\", response=\"" + response + "\", cnonce=\"" + cnonce + "\", nc=" + nc + (l.qop ? ", qop=auth" : "");
  server.reset();
  server._method = strcmp(l.method, "POST") == 0 ? HTTP_POST : HTTP_GET;
  server._uri = l.path;
  server.reqHeaders["Authorization"] = hdr.c_str();
  return auth(level);
}

void setUp(void){
  SD.reset();
  while(authSessions){ authSession* s = authSessions; authSessions = s->next; delete s; }
  delete[] adminH1; adminH1 = new uint8_t[16];
  hex2bin(adminH1, calcH1("admin", deviceName, "secret").c_str(), 16);
  delete[] userH1; userH1 = nullptr; localAccess = false;
  delete[] authRealm; authRealm = nullptr;
}
void tearDown(void){}

// B144: the password file records the device name the hashes were made with (the Digest realm), so the
// boot can keep it when a configuration names another device. A file from an older firmware has no realm
// and still loads.
static void test_password_file_keeps_its_realm(void){
  char* saved = deviceName; deviceName = charstar("house");
  hex2bin(adminH1, calcH1("admin", "house", "secret").c_str(), 16);      // as Setup makes them: this realm
  delete[] userH1; userH1 = new uint8_t[16];
  hex2bin(userH1, calcH1("user", "house", "viewer").c_str(), 16);
  localAccess = true;
  TEST_ASSERT_TRUE(authSavePwds());
  String file = SD.open("/IoTaWatt/auth.txt").readString();
  TEST_ASSERT_TRUE_MESSAGE(file.startsWith("realm:house\n"), file.c_str());
  authLoadPwds();                                              // frees what it replaces
  TEST_ASSERT_EQUAL_STRING("house", authRealm);
  TEST_ASSERT_NOT_NULL(adminH1);
  TEST_ASSERT_NOT_NULL(userH1);
  TEST_ASSERT_TRUE(localAccess);
  TEST_ASSERT_EQUAL_STRING(calcH1("admin", "house", "secret").c_str(), bin2hex(adminH1, 16).c_str());
  TEST_ASSERT_EQUAL_STRING(calcH1("user", "house", "viewer").c_str(), bin2hex(userH1, 16).c_str());
  delete[] deviceName; deviceName = saved;
}

static void test_password_file_without_realm_still_loads(void){
  std::string old = calcH1("admin", "house", "secret").c_str();          // 32 hex, as before 30Nov2026
  old += calcH1("user", "house", "viewer").c_str();
  old += (char)1;
  { File f = SD.open("/IoTaWatt/auth.txt", FILE_WRITE); f.write((const uint8_t*)old.data(), old.size()); }
  authRealm = charstar("stale");                               // as if a realm were remembered
  authLoadPwds();
  TEST_ASSERT_NULL(authRealm);
  TEST_ASSERT_EQUAL_STRING(calcH1("admin", "house", "secret").c_str(), bin2hex(adminH1, 16).c_str());
  TEST_ASSERT_EQUAL_STRING(calcH1("user", "house", "viewer").c_str(), bin2hex(userH1, 16).c_str());
  TEST_ASSERT_TRUE(localAccess);
  SD.remove("/IoTaWatt/auth.txt");
}

// The way browsers and Home Assistant log in: qop=auth, the request target with its query.
static void test_login_works(void){
  String n = challenge();
  Login l; TEST_ASSERT_TRUE(login(n, l));
  l.nc = 2; l.uri = "/query?select=[time.iso,Oven.watts]&begin=s-30s&end=s&group=30s"; l.path = "/query";
  TEST_ASSERT_TRUE(login(n, l));
  l.nc = 3; l.pwd = "wrong"; TEST_ASSERT_FALSE(login(n, l));
  l.nc = 4; l.pwd = "secret"; l.method = "POST"; l.uri = "/auth"; l.path = "/auth";
  TEST_ASSERT_TRUE(login(n, l));
}

// S26: without qop the hash doesn't cover nc, so a captured response could be replayed with new nc
// values; a response for another path or realm must not be accepted for this one.
static void test_digest_checks(void){
  String n = challenge();
  Login l; l.qop = false;
  TEST_ASSERT_FALSE_MESSAGE(login(n, l), "no qop");
  l = Login(); l.nc = 2; l.uri = "/status?wifi=yes"; l.path = "/command";          // signed for /status
  TEST_ASSERT_FALSE_MESSAGE(login(n, l), "other path");
  l = Login(); l.nc = 3; l.realm = "other-device";
  TEST_ASSERT_FALSE_MESSAGE(login(n, l), "other realm");
  l = Login(); l.nc = 4; TEST_ASSERT_TRUE(login(n, l));
  TEST_ASSERT_FALSE_MESSAGE(login(n, l), "replayed nc");
}

// S27 / S1: with no user password set, a login as "user" is refused; with one, a user login works for
// user-level requests and not for admin ones.
static void test_user_login(void){
  String n = challenge();
  Login l; l.user = "user"; l.pwd = "";
  TEST_ASSERT_FALSE_MESSAGE(login(n, l, authUser), "user without a user password");
  delete[] userH1; userH1 = new uint8_t[16];
  hex2bin(userH1, calcH1("user", deviceName, "reader").c_str(), 16);
  l.pwd = "reader"; l.nc = 2;
  TEST_ASSERT_TRUE(login(n, l, authUser));
  l.nc = 3;
  TEST_ASSERT_FALSE_MESSAGE(login(n, l, authAdmin), "user login for an admin request");
}

// S21: a flood of new challenges (unauthenticated requests) doesn't evict a session in use.
static void test_sessions_survive_a_flood(void){
  String n = challenge();
  Login l; TEST_ASSERT_TRUE(login(n, l));
  hostUTC += 5;
  for(int i = 0; i < 40; i++) challenge();
  l.nc = 2; TEST_ASSERT_TRUE_MESSAGE(login(n, l), "the logged-in session was evicted");
  TEST_ASSERT_TRUE(authCount() <= 8);                             // still bounded (S8)
}

// B105: after a restart (sessions gone) or a request out of order, the browser's saved login has an
// unknown nonce or an old nc. Then the 401 says stale=true, and the browser retries with the new nonce
// without asking for the password again. A wrong password still gets a plain 401 (the browser asks).
static bool lastChallengeStale(){ return server.sentHeaders["WWW-Authenticate"].find("stale=true") != std::string::npos; }

static void test_stale_login_retried_silently(void){
  String n = challenge();
  Login l; TEST_ASSERT_TRUE(login(n, l));
  while(authSessions){ authSession* s = authSessions; authSessions = s->next; delete s; }   // a restart
  l.nc = 2; TEST_ASSERT_FALSE(login(n, l));
  requestAuth();
  TEST_ASSERT_TRUE_MESSAGE(lastChallengeStale(), "restart: a right password with an old nonce must get stale=true");

  n = challenge();
  l = Login();
  for(l.nc = 2; l.nc <= 6; l.nc++) TEST_ASSERT_TRUE(login(n, l));   // the device remembers the last 4 nc
  l.nc = 1; TEST_ASSERT_FALSE(login(n, l));                      // arrived after 5 later ones
  requestAuth();
  TEST_ASSERT_TRUE_MESSAGE(lastChallengeStale(), "an old nc with the right password must get stale=true");

  l = Login(); l.nc = 1; l.pwd = "wrong"; TEST_ASSERT_FALSE(login(challenge(), l));
  requestAuth();
  TEST_ASSERT_FALSE_MESSAGE(lastChallengeStale(), "a wrong password must not get stale=true");
  l = Login(); l.nc = 6; l.pwd = "wrong"; TEST_ASSERT_FALSE(login("0123456789abcdef0123456789abcdef", l));
  requestAuth();
  TEST_ASSERT_FALSE_MESSAGE(lastChallengeStale(), "a wrong password with an unknown nonce must not get stale=true");
  TEST_ASSERT_TRUE(authCount() <= 8);
}

// B105 review: a long device name (config.txt isn't length-checked) still gets a whole header; a stale
// flag from a request that sent no 401 doesn't reach the next one's; a wrong password doesn't use up the
// session's nc values; a user login for an admin page stays a plain 401.
static void test_stale_edge_cases(void){
  char* name = deviceName;
  deviceName = (char*)"a-device-name-of-thirty-chars";
  setUp();                                                       // H1 for the new realm
  String n = challenge();
  Login l; TEST_ASSERT_TRUE(login(n, l));
  l.nc = 1; TEST_ASSERT_FALSE(login(n, l));                      // replayed nc, right password: stale
  requestAuth();
  std::string h = server.sentHeaders["WWW-Authenticate"];
  TEST_ASSERT_TRUE_MESSAGE(h.size() > 11 && h.compare(h.size() - 11, 11, ",stale=true") == 0, h.c_str());
  deviceName = name;
  setUp();

  n = challenge();
  l = Login(); TEST_ASSERT_TRUE(login(n, l));
  l.nc = 1; TEST_ASSERT_FALSE(login(n, l));                      // stale, but the caller sends no 401
  server.reset(); server._uri = "/status";
  TEST_ASSERT_FALSE(auth(authAdmin));                            // the next request has no login at all
  requestAuth();
  TEST_ASSERT_FALSE_MESSAGE(lastChallengeStale(), "stale flag leaked into the next request");

  n = challenge();
  l = Login(); l.nc = 1; l.pwd = "wrong"; TEST_ASSERT_FALSE(login(n, l));
  l.pwd = "secret"; TEST_ASSERT_TRUE_MESSAGE(login(n, l), "a wrong password used up nc=1");

  delete[] userH1; userH1 = new uint8_t[16];
  hex2bin(userH1, calcH1("user", deviceName, "reader").c_str(), 16);
  l = Login(); l.user = "user"; l.pwd = "reader"; l.nc = 1;
  TEST_ASSERT_FALSE(login(challenge(), l, authAdmin));
  requestAuth();
  TEST_ASSERT_FALSE_MESSAGE(lastChallengeStale(), "a user login for an admin page must not get stale=true");
}

int main(int, char**){
  hostUTC = 1795600000;
  UNITY_BEGIN();
  RUN_TEST(test_password_file_keeps_its_realm);
  RUN_TEST(test_password_file_without_realm_still_loads);
  RUN_TEST(test_login_works);
  RUN_TEST(test_digest_checks);
  RUN_TEST(test_user_login);
  RUN_TEST(test_sessions_survive_a_flood);
  RUN_TEST(test_stale_login_retried_silently);
  RUN_TEST(test_stale_edge_cases);
  return UNITY_END();
}
