// PRIVATE (never on the public fork): regression tests for the security fixes that can be host tested.
// S5: a release is checked completely (structure + signature) before anything is written.
#include <unity.h>
#include "host_release_deps.h"
bool unpackUpdate(String version);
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
  return UNITY_END();
}
