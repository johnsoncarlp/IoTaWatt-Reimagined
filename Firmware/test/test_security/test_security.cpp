// PRIVATE (never on the public fork): regression tests for the security fixes that can be host tested.
// S5: a release is checked completely (structure + signature) before anything is written.
#include <unity.h>
#include "host_release_deps.h"
bool unpackUpdate(String version);
bool unpackLocalUpdate(String version);
// The release key in these tests: the public half of testPriv (bytes i*7+3), so releases signed with
// testPriv are signed with the release key.
#define IOTAWATT_RELEASE_KEY 0x75,0x5c,0x4c,0xb9,0x25,0x6c,0xa7,0xcd,0xc4,0xac,0xfd,0xc6,0xcf,0xee,0xda,0x84,0x90,0x17,0xe5,0xb9,0xf9,0x51,0x4e,0x99,0x19,0x1b,0xd6,0x7e,0x0b,0x0d,0x42,0x76
#include "releaseFile.cpp"

static uint8_t testPriv[32], testPub[32];
struct RelFile { std::string name, data; };

static void put32(std::string& s, uint32_t v){ for(int i = 0; i < 4; i++) s += (char)(v >> (8 * i)); }
static std::string body(const char* version, const std::vector<RelFile>& files, const char* magic = "IotaWatt"){
  std::string b(magic, 8); b.append(version, 8);
  for(auto& f : files){
    b += "FILE"; put32(b, f.data.size());
    std::string name = f.name; name.resize(24, '\0'); b += name;
    b += f.data; b.append((8 - f.data.size() % 8) % 8, '\0');
  }
  return b;
}
static std::string sign(const std::string& b, const uint8_t* priv, const uint8_t* pub){
  uint8_t h[32]; SHA256 s; s.reset(); s.update(b.data(), b.size()); s.finalize(h, 32);
  uint8_t sig[64]; Ed25519::sign(sig, priv, pub, h, 32);
  return b + std::string((char*)sig, 64);
}
static void stage(const char* version, const std::string& blob){
  std::string path = std::string("/download/") + version + ".bin";
  auto d = SD.create(path.c_str()); d->writeAt(0, (const uint8_t*)blob.data(), blob.size()); d->size = blob.size();
}
static std::string read(const std::string& path){
  auto d = SD.data(path.c_str()); if(!d) return "<missing>";
  std::string s(d->size, 0); d->readAt(0, (uint8_t*)s.data(), d->size); return s;
}
static std::vector<RelFile> sampleFiles(){
  std::string fw; for(int i = 0; i < 70000; i++) fw += (char)(i * 31 + 7);     // not a multiple of 8 or 512
  return {{"INDEX.HTM", "<html>IoTaWatt</html>"}, {"TABLES.TXT", "{\"version\":\"0.0.9\"}"}, {"IOTAWATT.BIN", fw}};
}


static bool nothingWritten(const char* version){
  std::string dir = std::string("/") + version;
  return !SD.exists(dir.c_str()) && read("/config.txt") == "{\"orig\":1}";
}

void setUp(void){
  SD.reset(); hostLog.clear(); memcpy(publicKey, testPub, 32);
  auto c = SD.create("/config.txt"); c->writeAt(0, (const uint8_t*)"{\"orig\":1}", 10); c->size = 10;
}
void tearDown(void){}

// An interrupted download (no signature): rejected, nothing written, no endless loop.
static void test_missing_signature(void){
  stage("02_09_00", body("02_09_00", sampleFiles()));
  TEST_ASSERT_FALSE(unpackUpdate("02_09_00"));
  TEST_ASSERT_TRUE(nothingWritten("02_09_00"));
}

// Bad signature: rejected before any file is written (the old code wrote them first).
static void test_bad_signature_writes_nothing(void){
  std::string blob = sign(body("02_09_00", sampleFiles()), testPriv, testPub);
  blob[blob.size() - 1] ^= 1;
  stage("02_09_00", blob);
  TEST_ASSERT_FALSE(unpackUpdate("02_09_00"));
  TEST_ASSERT_TRUE(nothingWritten("02_09_00"));
}

// Validly signed but naming paths outside its directory, or an unterminated name: rejected.
static void test_path_names_rejected(void){
  const char* names[] = {"../config.txt", "/config.txt", "a/b.htm", "..", ".hidden", "x\\y", "AAAAAAAAAAAAAAAAAAAAAAAA", ""};
  for(const char* n : names){
    setUp();
    std::vector<RelFile> files = sampleFiles();
    files.insert(files.begin(), RelFile{n, "{\"pwned\":1}"});
    stage("02_09_00", sign(body("02_09_00", files), testPriv, testPub));
    TEST_ASSERT_FALSE_MESSAGE(unpackUpdate("02_09_00"), n);
    TEST_ASSERT_TRUE_MESSAGE(nothingWritten("02_09_00"), n);
  }
}

// Record lengths past the end, truncated files, tiny files: rejected, nothing written.
static void test_bad_lengths_rejected(void){
  std::string good = body("02_09_00", sampleFiles());
  std::string longRec = good; uint32_t big = 0x7FFFFFF0; memcpy(&longRec[16 + 4], &big, 4);
  std::string cases[] = {sign(longRec, testPriv, testPub), sign(good.substr(0, 16 + 20), testPriv, testPub),
                         good.substr(0, 40), std::string("IotaWatt02_09_00"), std::string()};
  for(auto& c : cases){
    setUp(); stage("02_09_00", c);
    TEST_ASSERT_FALSE(unpackUpdate("02_09_00"));
    TEST_ASSERT_TRUE(nothingWritten("02_09_00"));
  }
}

// A valid release still unpacks (sanity: the two-pass code didn't break the normal path).
static void test_valid_release_still_unpacks(void){
  auto files = sampleFiles();
  stage("02_09_00", sign(body("02_09_00", files), testPriv, testPub));
  TEST_ASSERT_TRUE(unpackUpdate("02_09_00"));
  TEST_ASSERT_EQUAL_STRING(files[0].data.c_str(), read("/02_09_00/INDEX.HTM").c_str());
}

// ---- uploads: a release made by scripts/make_release.py --update-key-file with the update key
// UPDATE_KEY_HEX (firmware "fw 02_09_t1 ", version 02_09_t1). Generated by the Python script, so the
// firmware's check is tested against an independent implementation.
static const unsigned char LOCAL_REL_HMAC[] = {73,111,116,97,87,97,116,116,48,50,95,48,57,95,116,49,70,73,76,69,12,0,0,0,73,79,84,65,87,65,84,84,46,66,73,78,0,0,0,0,0,0,0,0,0,0,0,0,102,119,32,48,50,95,48,57,95,116,49,32,0,0,0,0,188,66,191,161,229,226,52,220,32,48,155,186,88,15,86,15,18,29,223,43,170,98,88,105,98,62,97,31,62,80,113,59,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const char* UPDATE_KEY_HEX = "79d09b8860b574e50bdb55d12006e0fac72cd615ed943eb9f4c6a90f886aa649";   // 32 bytes, as set on the device

static void setUpdateKey(const char* hex){
  auto k = SD.create("/iotawatt/update.key"); k->writeAt(0, (const uint8_t*)hex, strlen(hex)); k->size = strlen(hex);
}
static void stageLocal(const std::string& blob){ stage("02_09_t1", blob); }
static std::string localBlob(){ return std::string((const char*)LOCAL_REL_HMAC, sizeof LOCAL_REL_HMAC); }

static void test_local_hmac_accepted_when_allowed(void){
  setUpdateKey(UPDATE_KEY_HEX); localUpdatesAllowed = true; stageLocal(localBlob());
  TEST_ASSERT_TRUE(unpackLocalUpdate("02_09_t1"));
  std::string bin = read("/02_09_t1/IOTAWATT.BIN");
  TEST_ASSERT_EQUAL_STRING("fw 02_09_t1 ", bin.substr(0, 12).c_str());
  localUpdatesAllowed = false;
}

static void test_local_hmac_rejected_otherwise(void){
  // not allowed by the admin
  setUpdateKey(UPDATE_KEY_HEX); localUpdatesAllowed = false; stageLocal(localBlob());
  TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  // allowed, but no key set / a different key / a malformed key file
  setUp(); localUpdatesAllowed = true; stageLocal(localBlob());
  TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  setUp(); localUpdatesAllowed = true; setUpdateKey("89d09b8860b574e50bdb55d12006e0fac72cd615ed943eb9f4c6a90f886aa649"); stageLocal(localBlob());
  TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  setUp(); localUpdatesAllowed = true; setUpdateKey("not hex at all"); stageLocal(localBlob());
  TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  // the auto-updater path never accepts it
  setUp(); localUpdatesAllowed = true; setUpdateKey(UPDATE_KEY_HEX); stageLocal(localBlob());
  TEST_ASSERT_FALSE(unpackUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  // tampered body, and a non-zero second half of the trailer
  for(size_t at : {(size_t)50, sizeof LOCAL_REL_HMAC - 1}){
    setUp(); localUpdatesAllowed = true; setUpdateKey(UPDATE_KEY_HEX);
    std::string b = localBlob(); b[at] ^= 1; stageLocal(b);
    TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t1")); TEST_ASSERT_TRUE(nothingWritten("02_09_t1"));
  }
  localUpdatesAllowed = false;
}

// Releases signed with the release key are accepted by the upload path too.
static void test_release_key_via_local_path(void){
  auto files = sampleFiles();
  stage("02_09_00", sign(body("02_09_00", files), testPriv, testPub));
  TEST_ASSERT_TRUE(unpackLocalUpdate("02_09_00"));
}

// A release signed by scripts/make_release.py --ed25519-key with a key other than the release key (as an
// official IoTaWatt release is): refused by both paths, also with the admin opt-in (version 02_09_t2).
static const unsigned char LOCAL_REL_ED[] = {73,111,116,97,87,97,116,116,48,50,95,48,57,95,116,50,70,73,76,69,12,0,0,0,73,79,84,65,87,65,84,84,46,66,73,78,0,0,0,0,0,0,0,0,0,0,0,0,102,119,45,98,121,116,101,115,45,49,50,51,0,0,0,0,23,194,46,42,156,246,93,155,62,122,10,152,183,81,70,33,81,56,109,45,229,27,32,11,183,10,227,17,111,236,157,242,159,225,255,68,84,255,143,222,241,157,25,240,29,145,58,145,89,132,169,171,107,85,170,92,235,248,207,145,111,2,107,15};
static void test_other_key_refused(void){
  std::string b((const char*)LOCAL_REL_ED, sizeof LOCAL_REL_ED);
  for(bool allowed : {false, true}){
    setUp(); localUpdatesAllowed = allowed; setUpdateKey(UPDATE_KEY_HEX); stage("02_09_t2", b);
    TEST_ASSERT_FALSE(unpackUpdate("02_09_t2"));
    TEST_ASSERT_FALSE(unpackLocalUpdate("02_09_t2"));
    TEST_ASSERT_TRUE(nothingWritten("02_09_t2"));
  }
  localUpdatesAllowed = false;
}

// S10: a small-order release key would let anyone forge a release. The verifier accepts R = identity,
// S = 0 for the identity key and any message; such keys (and the IoTaWatt key) are refused.
static void test_small_order_local_keys_refused(void){
  uint8_t sha[32]; for(int i = 0; i < 32; i++) sha[i] = (uint8_t)(i * 13 + 5);
  uint8_t forged[64] = {1};                                   // R = identity, S = 0
  uint8_t identity[32] = {1};
  TEST_ASSERT_TRUE_MESSAGE(Ed25519::verify(forged, identity, sha, 32), "the library accepts it: the check is needed");
  TEST_ASSERT_FALSE(releaseKeyVerifies(identity, forged, sha));
  for(int i = 0; i < 7; i++){
    uint8_t k[32]; memcpy(k, smallOrderKeys[i], 32);
    TEST_ASSERT_FALSE(releaseKeyUsable(k));
    k[31] |= 0x80;                                            // the other x sign
    TEST_ASSERT_FALSE(releaseKeyUsable(k));
  }
  TEST_ASSERT_TRUE(releaseKeyUsable(testPub));                // the release key in these tests
}

// S14: the version names the directory that is deleted and rewritten: only NN_NN_xx.
static void test_release_version_names(void){
  for(const char* v : {"02_08_03", "02_09_d6", "02_09_t1", "99_99_zz"}) TEST_ASSERT_TRUE_MESSAGE(releaseVersionValid(v), v);
  for(const char* v : {"iotawatt", "download", "02_09_D6", "02_09_d", "02_09_d66", "02-09-d6", "../confi", "02_0a_01", ""})
    TEST_ASSERT_FALSE_MESSAGE(releaseVersionValid(v), v);
  TEST_ASSERT_FALSE(releaseVersionValid(nullptr));
}

// S14: a validly signed release whose version is "iotawatt" must not delete /iotawatt.
static void test_release_version_system_directory(void){
  auto keep = SD.create("/iotawatt/iotalog.log"); keep->writeAt(0, (const uint8_t*)"data", 4); keep->size = 4;
  stage("iotawatt", sign(body("iotawatt", sampleFiles()), testPriv, testPub));
  TEST_ASSERT_FALSE(unpackLocalUpdate("iotawatt"));
  TEST_ASSERT_FALSE(unpackUpdate("iotawatt"));
  TEST_ASSERT_EQUAL_STRING("data", read("/iotawatt/iotalog.log").c_str());
}

// S22: the SD card fills up while a verified release is unpacked: rejected, nothing staged (a truncated
// file would be installed at the next boot).
static void test_card_full_while_unpacking(void){
  for(int64_t space : {(int64_t)10, (int64_t)5000, (int64_t)69990}){
    setUp();
    stage("02_09_00", sign(body("02_09_00", sampleFiles()), testPriv, testPub));
    hostSDSpace = space;
    TEST_ASSERT_FALSE(unpackUpdate("02_09_00"));
    hostSDSpace = -1;
    TEST_ASSERT_FALSE(SD.exists("/02_09_00/INDEX.HTM"));
    TEST_ASSERT_FALSE(SD.exists("/02_09_00/IOTAWATT.BIN"));
  }
}

// After an update: old release files, an abandoned upload and other versions' directories go; the
// running version's directory, the data logs, the config and other folders stay.
static void test_release_cleanup(void){
  auto put = [](const char* p){ auto f = SD.create(p); f->writeAt(0, (const uint8_t*)"x", 1); f->size = 1; };
  put("/download/03_00_d7.bin"); put("/download/03_00_d8.bin"); put("/download/upload.tmp"); put("/download/notes.txt");
  put("/03_00_d8/INDEX.HTM"); put("/03_00_d9/INDEX.HTM"); put("/iotawatt/iotalog.log"); put("/graphs/1.txt");
  SD.mkdir("/download"); SD.mkdir("/03_00_d8"); SD.mkdir("/03_00_d9"); SD.mkdir("/iotawatt"); SD.mkdir("/graphs");
  TEST_ASSERT_EQUAL_INT(4, releaseCleanup("03_00_d9"));
  for(const char* gone : {"/download/03_00_d7.bin", "/download/03_00_d8.bin", "/download/upload.tmp", "/03_00_d8/INDEX.HTM"})
    TEST_ASSERT_FALSE_MESSAGE(SD.exists(gone), gone);
  for(const char* kept : {"/download/notes.txt", "/03_00_d9/INDEX.HTM", "/iotawatt/iotalog.log", "/graphs/1.txt", "/config.txt"})
    TEST_ASSERT_TRUE_MESSAGE(SD.exists(kept), kept);
}

int main(int, char**){
  for(int i = 0; i < 32; i++) testPriv[i] = (uint8_t)(i * 7 + 3);
  Ed25519::derivePublicKey(testPub, testPriv);
  UNITY_BEGIN();
  RUN_TEST(test_missing_signature);
  RUN_TEST(test_bad_signature_writes_nothing);
  RUN_TEST(test_path_names_rejected);
  RUN_TEST(test_bad_lengths_rejected);
  RUN_TEST(test_valid_release_still_unpacks);
  RUN_TEST(test_card_full_while_unpacking);
  RUN_TEST(test_release_cleanup);
  RUN_TEST(test_local_hmac_accepted_when_allowed);
  RUN_TEST(test_local_hmac_rejected_otherwise);
  RUN_TEST(test_release_key_via_local_path);
  RUN_TEST(test_other_key_refused);
  RUN_TEST(test_small_order_local_keys_refused);
  RUN_TEST(test_release_version_names);
  RUN_TEST(test_release_version_system_directory);
  return UNITY_END();
}
