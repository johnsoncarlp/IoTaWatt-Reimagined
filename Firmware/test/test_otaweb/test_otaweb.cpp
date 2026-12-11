// PRIVATE (never on the public fork): the local update web handlers (webServer.cpp): who may upload a
// release or set the update key (S11, S13), and which versions are installed (S14, downgrades).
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

        // auth() as auth.cpp decides it (S37): "Unrestricted LAN access" opens reads only; the admin level
        // needs the admin login. (auth.cpp decides once per request; test_auth covers that.)
static bool hostLoggedIn = true;
bool auth(authLevel level){
  if(localAccess && level == authUser) return true;
  return hostLoggedIn;
}

static uint8_t adminHash[16];

void setUp(void){
  server.reset(); hostLog.clear(); SD.reset(); ESP.restarts = 0;
  hostLocalUnpacks.clear(); hostLocalUnpackResult = false;
  adminH1 = adminHash; hostLoggedIn = true; localAccess = false;
}
void tearDown(void){ adminH1 = nullptr; }

static std::string release(const char* version){                // header + some bytes (unpack is stubbed)
  return std::string("IotaWatt") + version + std::string(200, 'x');
}

        // One POST /update/upload as the core runs it: START, WRITE chunks, END (or ABORTED), then the
        // done handler. file = nullptr: a request without a file part (only the done handler runs).

static int hostRequestNumber = 0;                // each request gets its own Authorization
static void upload(const std::string* file, bool header = true, const char* older = nullptr, bool abort = false){
  server.reset();
  server.reqHeaders["Authorization"] = "Digest nc=" + std::to_string(++hostRequestNumber);   // each request its own
  server._uri = "/update/upload"; server._method = HTTP_POST;
  if(header) server.reqHeaders["X-IotaWatt-Update"] = "1";
  if(older) server.argv["older"] = older;
  if(file){
    HTTPUpload& u = server.upload();
    u.status = UPLOAD_FILE_START; handleUpdateUpload();
    if(server.client().stopped){                   // refused and closed: the library's next read usually
      u.status = UPLOAD_FILE_ABORTED; handleUpdateUpload();   // fails and it reports the abort (a fully
                                                   // buffered small one may reach the done handler: harmless)
      return;
    }
    for(size_t at = 0; at < file->size(); at += sizeof u.buf){
      u.currentSize = std::min(sizeof u.buf, file->size() - at);
      memcpy(u.buf, file->data() + at, u.currentSize);
      u.status = UPLOAD_FILE_WRITE; handleUpdateUpload();
    }
    u.status = abort ? UPLOAD_FILE_ABORTED : UPLOAD_FILE_END; handleUpdateUpload();
  }
  handleUpdateUploadDone();
}
static int lastCode(){ TEST_ASSERT_FALSE(server.responses.empty()); return server.responses.back().code; }

static void test_upload_installs_with_login_and_header(void){
  std::string r = release("02_09_d9");
  upload(&r);
  TEST_ASSERT_EQUAL_INT(1, (int)hostLocalUnpacks.size());
  TEST_ASSERT_EQUAL_STRING("02_09_d9", hostLocalUnpacks[0].c_str());
  TEST_ASSERT_EQUAL_INT(400, lastCode());                       // stub: not accepted
  TEST_ASSERT_EQUAL_INT(1, (int)server.responses.size());
}

// B143: the message log says when logging paused and for how long, so a gap in the data is explained.
static void test_upload_logs_the_pause(void){
  std::string r = release("02_09_d9");
  server.reset();
  server.reqHeaders["Authorization"] = "Digest nc=" + std::to_string(++hostRequestNumber);
  server.reqHeaders["X-IotaWatt-Update"] = "1";
  HTTPUpload& u = server.upload();
  u.status = UPLOAD_FILE_START; handleUpdateUpload();
  hostMillis += 42000;                                     // 42 s of transfer
  u.currentSize = r.size(); memcpy(u.buf, r.data(), r.size());
  u.status = UPLOAD_FILE_WRITE; handleUpdateUpload();
  u.status = UPLOAD_FILE_END; handleUpdateUpload();
  bool paused = false, received = false;
  for(auto& l : hostLog){
    if(l.find("logging pauses until it is installed") != std::string::npos) paused = true;
    if(l.find("upload received in 42 seconds") != std::string::npos) received = true;
  }
  TEST_ASSERT_TRUE_MESSAGE(paused, "the upload's start was not logged");
  TEST_ASSERT_TRUE_MESSAGE(received, "the upload's duration was not logged");
}

// B147: logging is paused while a release arrives, so the datalog watchdog (300 s since the last entry)
// restarted the device in the middle of a slow one (268 s on 1 Dec 2026). An authorized upload holds it off
// with every chunk it receives; one whose login was refused doesn't.
static void test_upload_holds_off_the_watchdog(void){
  std::string r = release("02_09_d9") + std::string(3 * 2048, 'y');   // several chunks
  hostWDTFeeds.clear();
  upload(&r);
  TEST_ASSERT_TRUE_MESSAGE(hostWDTFeeds.size() >= 4, "an authorized upload didn't hold the watchdog off per chunk");
  hostWDTFeeds.clear();
  hostLoggedIn = false;
  upload(&r);
  hostLoggedIn = true;
  TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)hostWDTFeeds.size(), "an upload with a refused login held the watchdog off");
}

// S11: no admin password means any page a browser on the network opens could post here.
static void test_upload_needs_admin_password(void){
  adminH1 = nullptr;
  std::string r = release("02_09_d9");
  upload(&r);
  TEST_ASSERT_EQUAL_INT(403, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  TEST_ASSERT_FALSE(SD.exists("/download/upload.tmp"));
}

// S11: "local access without a password" doesn't count for updates; a real login is needed.
static void test_upload_ignores_local_access(void){
  hostLoggedIn = false; localAccess = true;
  std::string r = release("02_09_d9");
  upload(&r);
  TEST_ASSERT_EQUAL_INT(401, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
}

// S37: a refused upload is answered once, at its start, and its connection closed so the body isn't read
// (no sampling or logging meanwhile). Nothing is stored.
static void test_refused_upload_closed_at_start(void){
  hostLoggedIn = false;
  std::string r = release("02_09_d9") + std::string(4 * 2048, 'z');
  upload(&r);
  TEST_ASSERT_EQUAL_INT(1, (int)server.responses.size());
  TEST_ASSERT_EQUAL_INT(401, lastCode());
  TEST_ASSERT_TRUE_MESSAGE(server.client().stopped, "the connection stayed open: the body would still be read");
  TEST_ASSERT_FALSE(SD.exists("/download/upload.tmp"));
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  hostLoggedIn = true;
}

// S11: a cross-site form can't add the header; without it nothing is installed.
static void test_upload_needs_header(void){
  std::string r = release("02_09_d9");
  upload(&r, false);
  TEST_ASSERT_EQUAL_INT(403, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
}

// S13: an authorised upload that never reached the done handler must not authorise the next request.
static void test_stale_authorisation_not_reused(void){
  std::string r = release("02_09_d9");
  server.reset(); server.reqHeaders["X-IotaWatt-Update"] = "1";
  server.reqHeaders["Authorization"] = "Digest nc=" + std::to_string(++hostRequestNumber);
  HTTPUpload& u = server.upload();
  u.status = UPLOAD_FILE_START; handleUpdateUpload();
  u.currentSize = r.size(); memcpy(u.buf, r.data(), r.size());
  u.status = UPLOAD_FILE_WRITE; handleUpdateUpload();
  u.status = UPLOAD_FILE_END; handleUpdateUpload();             // the core then skipped the done handler
  hostLoggedIn = false;
  upload(nullptr);                                               // someone else, no file part, no login
  TEST_ASSERT_EQUAL_INT(401, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  hostLoggedIn = true;
  upload(nullptr);                                               // logged in, but no file in this request
  TEST_ASSERT_EQUAL_INT(400, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
}

static void test_aborted_upload_not_installed(void){
  std::string r = release("02_09_d9");
  upload(&r, true, nullptr, true);
  TEST_ASSERT_EQUAL_INT(400, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  TEST_ASSERT_FALSE(SD.exists("/download/upload.tmp"));
}

// S14: the version must be NN_NN_xx; older than the running firmware only when asked.
static void test_versions(void){
  std::string bad = release("iotawatt");
  upload(&bad);
  TEST_ASSERT_EQUAL_INT(400, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  std::string old = release("02_08_03");                        // running: IOTAWATT_VERSION 02_08_04 (shim)
  upload(&old);
  TEST_ASSERT_EQUAL_INT(409, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  upload(&old, true, "yes");
  TEST_ASSERT_EQUAL_INT(1, (int)hostLocalUnpacks.size());
  std::string same = release(IOTAWATT_VERSION);                 // reinstalling the same version is fine
  upload(&same);
  TEST_ASSERT_EQUAL_INT(2, (int)hostLocalUnpacks.size());
}

// B104: a letter in the last field marks a pre-release of NN_NN_00, older than any release of it. With a
// plain strcmp, 03_00_00 sorted before 03_00_r1 (3.0.0 refused on a release candidate) and 02_08_d1 after
// 02_08_04. Since 1.0 (F30) the fork's numbers restart below the original's: an official 02_08_xx counts
// as newer (refused by its signature, not as older), and 03_00_r3 to 01_00_r1 needs "Allow an older version".
static void test_version_order(void){
  struct { const char *a, *b; int want; } c[] = {
    {"03_00_00", "03_00_r1", 1}, {"03_00_r1", "03_00_00", -1}, {"03_00_r2", "03_00_r1", 1},
    {"03_00_f2", "03_00_r1", -1}, {"03_00_e9", "03_00_f1", -1}, {"03_00_01", "03_00_00", 1},
    {"03_01_d1", "03_00_05", 1}, {"02_09_d6", "02_08_03", 1}, {"03_00_r1", "03_00_r1", 0},
    {"01_00_00", "01_00_r1", 1}, {"02_08_03", "01_00_r1", 1}, {"01_00_r1", "03_00_r3", -1},
  };
  for(auto& k : c){
    int got = releaseVersionCompare(k.a, k.b);
    got = got < 0 ? -1 : got > 0 ? 1 : 0;
    char msg[40]; snprintf(msg, sizeof msg, "%s vs %s", k.a, k.b);
    TEST_ASSERT_EQUAL_INT_MESSAGE(k.want, got, msg);
  }
  std::string pre = release("02_08_d1");                         // running 02_08_04: a 2.8.0 pre-release is older
  upload(&pre);
  TEST_ASSERT_EQUAL_INT_MESSAGE(409, lastCode(), "a pre-release of an older version was taken as newer");
  std::string next = release("02_09_d1");                        // a 2.9.0 pre-release is newer
  upload(&next);
  TEST_ASSERT_EQUAL_INT(1, (int)hostLocalUnpacks.size());
}

// S16: an upload larger than a release can be, or one the card can't hold, isn't stored or installed.
static void test_upload_limits(void){
  std::string big = release("02_09_d9") + std::string(2000000, 'y');
  upload(&big);
  TEST_ASSERT_EQUAL_INT(413, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  TEST_ASSERT_FALSE(SD.exists("/download/upload.tmp"));
  std::string r = release("02_09_d9");
  hostSDSpace = 100;
  upload(&r);
  hostSDSpace = -1;
  TEST_ASSERT_EQUAL_INT(413, lastCode());
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
  upload(&r);                                                    // and the next upload is fine
  TEST_ASSERT_EQUAL_INT(1, (int)hostLocalUnpacks.size());
}

// An upload needs room for the file and its unpacked copy: refused up front on a nearly full card.
static void test_upload_needs_room(void){
  std::string r = release("02_09_d9");
  hostSDSpace = 3000000;
  upload(&r);
  hostSDSpace = -1;
  TEST_ASSERT_EQUAL_INT(413, lastCode());
  TEST_ASSERT_TRUE(server.responses.back().body.find("too full") != std::string::npos);
  TEST_ASSERT_EQUAL_INT(0, (int)hostLocalUnpacks.size());
}

static void keyRequest(const char* key, bool header = true){
  server.reset(); server._uri = "/update/key"; server._method = HTTP_POST;
  auth(authAdmin);                                               // the router's serverOn(authAdmin) check
  if(header) server.reqHeaders["X-IotaWatt-Update"] = "1";
  server.argv["key"] = key;
  handleUpdateKey();
}
static void putKey(const char* hex){
  auto k = SD.create("/iotawatt/update.key"); k->writeAt(0, (const uint8_t*)hex, strlen(hex)); k->size = strlen(hex);
}

// S11: the update key is what unsigned uploads are checked with: same rules as an upload.
static void test_update_key_rules(void){
  putKey("old");
  keyRequest("0123456789abcdef0123456789abcdef0123456789ABCDEF0123456789abcdef", false);
  TEST_ASSERT_EQUAL_INT(403, lastCode());
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/update.key"));
  adminH1 = nullptr; keyRequest("0123456789abcdef0123456789abcdef0123456789ABCDEF0123456789abcdef");
  TEST_ASSERT_EQUAL_INT(403, lastCode());
  adminH1 = adminHash; hostLoggedIn = false; localAccess = true; keyRequest("0123456789abcdef0123456789abcdef0123456789ABCDEF0123456789abcdef");
  TEST_ASSERT_EQUAL_INT(401, lastCode());
  TEST_ASSERT_TRUE(SD.exists("/iotawatt/update.key"));
  hostLoggedIn = true; localAccess = false;
  for(const char* bad : {"short", "a passphrase, not a key, however long it is: it could be guessed offline",
                         "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdeg",    // not hex
                         "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde"}){   // 63 digits
    keyRequest(bad);                                             // S12; S17: a rejected key keeps the old one
    TEST_ASSERT_EQUAL_INT(400, lastCode());
    TEST_ASSERT_TRUE(SD.exists("/iotawatt/update.key"));
  }
  keyRequest("0123456789abcdef0123456789abcdef0123456789ABCDEF0123456789abcdef");
  TEST_ASSERT_EQUAL_INT(200, lastCode());
  TEST_ASSERT_EQUAL_INT(64, (int)SD.data("/iotawatt/update.key")->size);
  { auto d = SD.data("/iotawatt/update.key"); std::string k(64, 0); d->readAt(0, (uint8_t*)k.data(), 64);
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", k.c_str()); }   // stored as given, lowercase
  keyRequest("");
  TEST_ASSERT_EQUAL_INT(200, lastCode());
  TEST_ASSERT_FALSE(SD.exists("/iotawatt/update.key"));
}

int main(int, char**){
  UNITY_BEGIN();
  RUN_TEST(test_upload_installs_with_login_and_header);
  RUN_TEST(test_upload_logs_the_pause);
  RUN_TEST(test_upload_holds_off_the_watchdog);
  RUN_TEST(test_upload_needs_admin_password);
  RUN_TEST(test_upload_ignores_local_access);
  RUN_TEST(test_refused_upload_closed_at_start);
  RUN_TEST(test_upload_needs_header);
  RUN_TEST(test_stale_authorisation_not_reused);
  RUN_TEST(test_aborted_upload_not_installed);
  RUN_TEST(test_versions);
  RUN_TEST(test_version_order);
  RUN_TEST(test_upload_limits);
  RUN_TEST(test_upload_needs_room);
  RUN_TEST(test_update_key_rules);
  return UNITY_END();
}
