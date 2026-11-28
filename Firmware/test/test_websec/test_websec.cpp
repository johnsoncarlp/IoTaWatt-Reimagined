// PRIVATE (never on the public fork until the S* fixes are published): web server access checks.
// S20: SD paths SdFat would rewrite (trailing dot or space, "//", "." and ".." components) are refused
// before any check; the /iotawatt directory can't be deleted. S25: /esp_spiffs/ needs a login. S28: state
// changes from another site (Sec-Fetch-Site) are refused; read-only requests (Home Assistant's) aren't.
// S29: no GET /update. S30: uploads to the ESP filesystem need the same confirmation.
// S31: /graph/delete deletes only graphs.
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

// S30: an upload to the ESP filesystem from another site is refused at its start, like one to the SD.
static void test_spiffs_upload_needs_confirmation(void){
  hostSpiffsWrites = 0;
  server.reset(); server._uri = "/edit"; server._method = HTTP_POST; server.reqHeaders["Sec-Fetch-Site"] = "cross-site";
  HTTPUpload& u = server.upload();
  u.filename = "/esp_spiffs/burden.txt"; u.status = UPLOAD_FILE_START; handleFileUpload();
  memcpy(u.buf, "evil", 4); u.currentSize = 4; u.status = UPLOAD_FILE_WRITE; handleFileUpload();
  u.status = UPLOAD_FILE_END; handleFileUpload();
  TEST_ASSERT_EQUAL_INT_MESSAGE(0, hostSpiffsWrites, "a cross-site upload wrote to the ESP filesystem");
  TEST_ASSERT_EQUAL_INT(403, lastCode());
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

// S28: changes requested by a browser from another site are refused; the pages, scripts and typed URLs work.
// confirm: false = sent by a browser from another site (Sec-Fetch-Site: cross-site), true = from the
// IoTaWatt's own page (it adds X-IotaWatt-Request).
static const HostResponse& call(HTTPMethod m, const char* uri, std::initializer_list<std::pair<const char*, std::string>> a,
                                bool confirm, const char* fetchSite = "cross-site"){
  server.reset(); server._method = m; server._uri = uri;
  for(auto& kv : a) server.argv[kv.first] = kv.second;
  if(confirm){ server.reqHeaders["X-IotaWatt-Request"] = "1"; server.reqHeaders["Sec-Fetch-Site"] = "same-origin"; }
  else if(fetchSite) server.reqHeaders["Sec-Fetch-Site"] = fetchSite;
  webGuard = WebGuard();
  handleRequest();
  TEST_ASSERT_FALSE(server.responses.empty());
  return server.responses.back();
}

static void test_changes_need_confirmation(void){
  ESP.restarts = 0;
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_GET, "/command", {{"restart", "yes"}}, false).code);
  TEST_ASSERT_EQUAL_INT(0, ESP.restarts);
  call(HTTP_GET, "/command", {{"restart", "yes"}}, true);
  TEST_ASSERT_EQUAL_INT(1, ESP.restarts);
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_GET, "/command", {{"deletelog", "both"}}, false).code);
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/iotalog.log"));
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_GET, "/command", {{"disconnect", "yes"}}, false).code);
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_GET, "/update", {{"release", "02_08_03"}}, false).code);
  hostSavedPwds = 0;
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_POST, "/auth", {{"newadmin", "x"}}, false).code);
  TEST_ASSERT_EQUAL_INT(0, hostSavedPwds);
  hostWifiSwitches.clear();
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_POST, "/wifi", {{"ssid", "Evil"}, {"psk", "longenough"}}, false).code);
  TEST_ASSERT_EQUAL_INT(0, (int)hostWifiSwitches.size());               // another site can't move it to its network
  for(const char* g : {"/graph/create", "/graph/update", "/graph/delete"})
    TEST_ASSERT_EQUAL_INT_MESSAGE(403, call(HTTP_POST, g, {{"data", "{}"}}, false).code, g);
}

// Unchanged: a script or curl (no Sec-Fetch-Site), a URL typed into the address bar ("none"), and a
// same-origin request without the header (an older copy of a page) still change things.
static void test_scripts_and_typed_urls_unchanged(void){
  ESP.restarts = 0;
  call(HTTP_GET, "/command", {{"restart", "yes"}}, false, nullptr);         // curl
  call(HTTP_GET, "/command", {{"restart", "yes"}}, false, "none");          // typed
  call(HTTP_GET, "/command", {{"restart", "yes"}}, false, "same-origin");
  TEST_ASSERT_EQUAL_INT(3, ESP.restarts);
  TEST_ASSERT_EQUAL_INT(403, call(HTTP_GET, "/command", {{"restart", "yes"}}, false, "same-site").code);
  TEST_ASSERT_EQUAL_INT(3, ESP.restarts);
}

// An upload (/edit POST, handled outside handleRequest) from another site is refused at its start.
static void test_upload_needs_confirmation(void){
  server.reset(); server._uri = "/edit"; server._method = HTTP_POST; server.reqHeaders["Sec-Fetch-Site"] = "cross-site";
  HTTPUpload& u = server.upload();
  u.filename = "/index.htm"; u.status = UPLOAD_FILE_START; handleFileUpload();
  memcpy(u.buf, "<evil>", 6); u.currentSize = 6; u.status = UPLOAD_FILE_WRITE; handleFileUpload();
  u.status = UPLOAD_FILE_END; handleFileUpload();
  TEST_ASSERT_EQUAL_INT(403, lastCode());
  auto d = SD.data("/index.htm"); std::string c(d->size, 0); d->readAt(0, (uint8_t*)c.data(), d->size);
  TEST_ASSERT_EQUAL_STRING("<html>", c.c_str());
}

// S31: /graph/delete takes a graph's id (its file name in /graphs), not a path: "../" ids are refused,
// and the config, the auth file and the data log stay. A real id is still deleted.
static void test_graph_delete_only_graphs(void){
  SD.mkdir("graphs"); put("/graphs/AbC+12_x.txt", "{}");
  for(const char* id : {"../config.txt", "../iotawatt/auth.txt", "..%2fconfig.txt", "../iotawatt/iotalog.log",
                        "/config.txt", "a/b.txt", "", ".txt", "x.htm", "..", "AbC+12_x.txt/"}){
    TEST_ASSERT_EQUAL_INT_MESSAGE(400, call(HTTP_POST, "/graph/delete", {{"id", id}}, true).code, id);
  }
  TEST_ASSERT_TRUE(SD.exists("/config.txt"));
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/auth.txt"));
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/iotalog.log"));
  TEST_ASSERT_EQUAL_INT(200, call(HTTP_POST, "/graph/delete", {{"id", "AbC+12_x.txt"}}, true).code);
  TEST_ASSERT_FALSE(SD.exists("/graphs/AbC+12_x.txt"));
}

// S29: GET /update?release= installed a release from /download/ without the local-update checks (an
// admin password set, a Digest login, the page's header, no older version without asking). It's gone:
// releases are installed only through POST /update/upload.
static void test_get_update_gone(void){
  hostUnpackCalls = 0;
  put("/download/03_00_d1.bin", "IotaWatt03_00_d1");
  TEST_ASSERT_NOT_EQUAL(200, call(HTTP_GET, "/update", {{"release", "03_00_d1"}}, true).code);
  TEST_ASSERT_EQUAL_INT_MESSAGE(0, hostUnpackCalls, "GET /update unpacked a release");
}

// Unchanged: read-only requests need no header. These are Home Assistant's (iotawattpy), and the
// measuring /command actions.
static void test_read_only_unchanged(void){
  TEST_ASSERT_EQUAL_INT(200, call(HTTP_GET, "/status", {{"wifi", "yes"}}, false).code);
  TEST_ASSERT_EQUAL_INT(200, call(HTTP_GET, "/status", {{"inputs", "yes"}, {"outputs", "yes"}}, false).code);
  TEST_ASSERT_NOT_EQUAL(403, call(HTTP_GET, "/query", {{"show", "series"}}, false).code);
  TEST_ASSERT_NOT_EQUAL(403, call(HTTP_GET, "/query", {{"select", "[time.iso,x.watts]"}, {"begin", "y"}, {"end", "s"}, {"group", "all"}}, false).code);
  TEST_ASSERT_NOT_EQUAL(403, call(HTTP_GET, "/command", {{"sample", "0"}}, false).code);
  TEST_ASSERT_NOT_EQUAL(403, call(HTTP_GET, "/graph/getallplus", {}, false).code);
  TEST_ASSERT_NOT_EQUAL(403, call(HTTP_GET, "/index.htm", {}, false).code);
}

int main(int, char**){
  UNITY_BEGIN();
  RUN_TEST(test_sd_path_safe);
  RUN_TEST(test_aliases_not_served);
  RUN_TEST(test_delete_protection);
  RUN_TEST(test_upload_alias);
  RUN_TEST(test_spiffs_needs_login);
  RUN_TEST(test_spiffs_upload_authenticated);
  RUN_TEST(test_spiffs_upload_needs_confirmation);
  RUN_TEST(test_graph_delete_only_graphs);
  RUN_TEST(test_case_insensitive_checks);
  RUN_TEST(test_changes_need_confirmation);
  RUN_TEST(test_scripts_and_typed_urls_unchanged);
  RUN_TEST(test_upload_needs_confirmation);
  RUN_TEST(test_read_only_unchanged);
  RUN_TEST(test_get_update_gone);
  return UNITY_END();
}
