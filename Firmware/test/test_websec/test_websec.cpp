// PRIVATE (never on the public fork until the S* fixes are published): web server access checks.
// S20: SD paths SdFat would rewrite (trailing dot or space, "//", "." and ".." components) are refused
// before any check; the /iotawatt directory can't be deleted. S25: /esp_spiffs/ needs a login.
#include <unity.h>
#define IOTAWATT_HOST_WEB
#include "host_web_deps.h"
#include "IotaLog.cpp"
#include "IotaScript.cpp"
#include "timeRules.cpp"
#include "utilities.cpp"
#include "jsonSplit.cpp"                       // JsonSummary: the config+1 upload reads the device name
#include "xurl.cpp"
#include "splitstr.cpp"
#include "iotaInputChannel.cpp"
#include "uploaders/Uploader.cpp"
#include "uploaders/influxBase.cpp"
#include "uploaders/influxDB_uploader.cpp"
#include "CSVquery.cpp"
#include "webGuard.cpp"
#include "webServer.cpp"
#include "graphSave.cpp"
#include "webui.cpp"

        // auth() as auth.cpp decides it for these tests: logged in at the given level or not.
static bool hostUserOK = true, hostAdminOK = true;
bool auth(authLevel level){ return level == authAdmin ? hostAdminOK : hostUserOK; }

static void put(const char* p, const char* s){ auto f = SD.create(p); f->writeAt(0, (const uint8_t*)s, strlen(s)); f->size = strlen(s); }
static int lastCode(){ TEST_ASSERT_FALSE(server.responses.empty()); return server.responses.back().code; }
static bool leaked(const char* secret){
  if(server._client.written.find(secret) != std::string::npos) return true;
  for(auto& r : server.responses) if(r.body.find(secret) != std::string::npos) return true;
  return false;
}

void setUp(void){
  server.reset(); hostLog.clear(); SD.reset(); hostSpiffs.clear(); hostUserOK = hostAdminOK = true;
  put("/iotawatt/auth.txt", "SECRET-AUTH"); put("/config.txt", "{\"SECRET\":1}");
  put("/iotawatt/iotalog.log", "LOG"); put("/index.htm", "<html>");
}
void tearDown(void){}

static void test_sd_path_safe(void){
  for(const char* ok : {"/", "/index.htm", "/iotawatt/", "/iotawatt/iotamsgs.txt", "/graphs/a b.txt", "/esp_spiffs/x.txt"})
    TEST_ASSERT_TRUE_MESSAGE(sdPathSafe(ok), ok);
  for(const char* bad : {"", "index.htm", "//iotawatt/auth.txt", "/iotawatt//auth.txt", "/iotawatt/auth.txt.",
                         "/iotawatt/auth.txt ", "/iotawatt./auth.txt", "/./config.txt", "/../config.txt",
                         "/a/..", "/config.txt.", "/a\\b", "/...", "/x. /y"})
    TEST_ASSERT_FALSE_MESSAGE(sdPathSafe(bad), bad);
  TEST_ASSERT_FALSE(sdPathSafe(nullptr));
}

// S20: aliases of the auth file and the config aren't served (403 before; here 400), even to admin.
static void test_aliases_not_served(void){
  for(const char* alias : {"/iotawatt/auth.txt.", "//iotawatt/auth.txt", "/iotawatt/auth.txt ", "/iotawatt//auth.txt"}){
    server.reset(); server._uri = alias;
    loadFromSdCard(String(alias));
    TEST_ASSERT_FALSE_MESSAGE(leaked("SECRET-AUTH"), alias);
    TEST_ASSERT_EQUAL_INT_MESSAGE(400, lastCode(), alias);
  }
  hostAdminOK = false;                                  // a user-level login and a config alias
  for(const char* alias : {"/config.txt.", "/CONFIG.TXT.", "//config.txt"}){
    server.reset(); server._uri = alias;
    loadFromSdCard(String(alias));
    TEST_ASSERT_FALSE_MESSAGE(leaked("SECRET"), alias);
  }
}

// S20: protected files can't be deleted through an alias; the /iotawatt directory can't be deleted.
static void test_delete_protection(void){
  for(const char* p : {"/config.txt.", "/iotawatt/auth.txt.", "//iotawatt/iotalog.log", "/iotawatt", "/IoTaWatt/", "/iotawatt/"}){
    server.reset(); server._method = HTTP_DELETE; server.argv["path"] = p;
    handleDelete();
    TEST_ASSERT_TRUE_MESSAGE(lastCode() == 400 || lastCode() == 403, p);
  }
  TEST_ASSERT_TRUE(SD.exists("/config.txt"));
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/auth.txt"));
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/iotalog.log"));
}

// S20: an upload named like the config with a trailing dot doesn't overwrite it.
static void test_upload_alias(void){
  server.reset(); server._uri = "/edit"; server._method = HTTP_POST;
  HTTPUpload& u = server.upload();
  u.filename = "/config.txt."; u.status = UPLOAD_FILE_START; handleFileUpload();
  memcpy(u.buf, "{\"evil\":1}", 10); u.currentSize = 10; u.status = UPLOAD_FILE_WRITE; handleFileUpload();
  u.status = UPLOAD_FILE_END; handleFileUpload();
  auto d = SD.data("/config.txt"); std::string c(d->size, 0); d->readAt(0, (uint8_t*)c.data(), d->size);
  TEST_ASSERT_EQUAL_STRING("{\"SECRET\":1}", c.c_str());
}

// S25: files on the ESP's own filesystem (the burden file: settings) were served before any login; they
// are control plane now: admin.
static void test_spiffs_needs_login(void){
  hostUserOK = true; hostAdminOK = false;
  server.reset(); server._uri = "/esp_spiffs/burden.txt";
  loadFromSdCard(String("/esp_spiffs/burden.txt"));
  TEST_ASSERT_FALSE(leaked("BURDEN"));
  TEST_ASSERT_EQUAL_INT(401, lastCode());
  hostAdminOK = true;                                   // admin: on to the file (the stand-in has none)
  server.reset(); server._uri = "/esp_spiffs/burden.txt";
  loadFromSdCard(String("/esp_spiffs/burden.txt"));
  TEST_ASSERT_EQUAL_INT(404, lastCode());
}

// S27 regression tests for the first fixes.
// S2: an upload to the ESP filesystem is authenticated at its start, and that covers only that upload:
// chunks of a refused upload, and chunks without a START, write nothing.
static void test_spiffs_upload_authenticated(void){
  hostSpiffsWrites = 0; hostAdminOK = false;
  server.reset(); server._uri = "/edit"; server._method = HTTP_POST;
  HTTPUpload& u = server.upload();
  u.filename = "/esp_spiffs/x.txt"; u.status = UPLOAD_FILE_START; handleFileUpload();
  memcpy(u.buf, "evil", 4); u.currentSize = 4; u.status = UPLOAD_FILE_WRITE; handleFileUpload();
  u.status = UPLOAD_FILE_END; handleFileUpload();
  TEST_ASSERT_EQUAL_INT(0, hostSpiffsWrites);
  u.status = UPLOAD_FILE_WRITE; handleFileUpload();             // a stray chunk, no START
  TEST_ASSERT_EQUAL_INT(0, hostSpiffsWrites);
  hostAdminOK = true;
  u.status = UPLOAD_FILE_START; handleFileUpload();
  u.status = UPLOAD_FILE_WRITE; handleFileUpload();
  u.status = UPLOAD_FILE_END; handleFileUpload();
  TEST_ASSERT_EQUAL_INT(2, hostSpiffsWrites);                     // created, then the chunk
}

// S3: the SD card ignores case, and so do the access checks: /CONFIG.TXT isn't served to a user login,
// the auth file isn't served at all, the config and logs can't be deleted in another case.
static void test_case_insensitive_checks(void){
  hostAdminOK = false;
  for(const char* p : {"/CONFIG.TXT", "/Config.txt"}){
    server.reset(); server._uri = p; loadFromSdCard(String(p));
    TEST_ASSERT_FALSE_MESSAGE(leaked("SECRET"), p);
  }
  hostAdminOK = true;
  server.reset(); server._uri = "/IOTAWATT/AUTH.TXT"; loadFromSdCard(String("/IOTAWATT/AUTH.TXT"));
  TEST_ASSERT_FALSE(leaked("SECRET-AUTH"));
  for(const char* p : {"/CONFIG.TXT", "/IoTaWatt/IotaLog.log"}){
    server.reset(); server._method = HTTP_DELETE; server.argv["path"] = p; handleDelete();
    TEST_ASSERT_EQUAL_INT_MESSAGE(403, lastCode(), p);
  }
  TEST_ASSERT_TRUE(SD.exists("/config.txt"));
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/iotalog.log"));
}

int main(int, char**){
  UNITY_BEGIN();
  RUN_TEST(test_sd_path_safe);
  RUN_TEST(test_aliases_not_served);
  RUN_TEST(test_delete_protection);
  RUN_TEST(test_upload_alias);
  RUN_TEST(test_spiffs_needs_login);
  RUN_TEST(test_spiffs_upload_authenticated);
  RUN_TEST(test_case_insensitive_checks);
  return UNITY_END();
}
