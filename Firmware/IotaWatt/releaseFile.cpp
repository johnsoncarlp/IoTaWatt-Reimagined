// unpackUpdate(): release-file checking and unpacking (from updater.cpp; host tested in test/test_release).
#ifdef IOTAWATT_HOST_TEST
#include "host_release_deps.h"          // host unit tests (Firmware/test/shim)
#else
#include "IotaWatt.h"
#endif

/**************************************************************************************************
 * bool unpackUpdate(String version)
 *
 * Unpack the release file download/<version>.bin into the directory <version>: support files to be
 * installed at the next restart, and iotawatt.bin with its MD5 appended for installUpdate().
 *
 * Release file: "IotaWatt" + 8-byte version, then records ("FILE", uint32 length, 24-byte
 * null-terminated name, data padded to a multiple of 8), then a 64-byte Ed25519 signature of the
 * SHA-256 of everything before it, made with the IoTaWatt release key.
 *
 * Nothing is written until the whole file has been checked (S5): pass 1 validates the structure
 * (lengths within the file, names that are plain file names) and verifies the signature; only then
 * does pass 2 create the files. Returns true if the release verified and contains iotawatt.bin.
 *************************************************************************************************/

struct releaseRecordHeader {
  char     file[4];
  uint32_t len;
  char     name[24];
};

        // A release may only name plain files: letters, digits, '.', '_' and '-', not starting with
        // '.', null-terminated within the 24 bytes.

static bool releaseNameValid(const char* name){
  size_t len = strnlen(name, 24);
  if(len == 0 || len == 24 || name[0] == '.') return false;
  for(size_t i=0; i<len; i++){
    char c = name[i];
    if( ! (isalnum((unsigned char)c) || c == '.' || c == '_' || c == '-')) return false;
  }
  return true;
}

static uint32_t releasePadded(uint32_t len){ return len + ((8 - len % 8) % 8); }

        // Pass 1: walk the records within bodySize bytes after the 16-byte header, hashing everything.

static bool releaseCheck(File& releaseFile, uint32_t bodySize, const char* version, uint8_t* sha, bool& binaryFound){
  SHA256 sha256;
  sha256.reset();
  uint8_t header[16];
  if(releaseFile.read(header, 16) != 16) return false;
  if(memcmp(header, "IotaWatt", 8) != 0 || memcmp(header + 8, version, 8) != 0){
    log("Updater: release file header invalid.");
    return false;
  }
  sha256.update(header, 16);
  uint32_t remaining = bodySize - 16;
  uint8_t* buff = new uint8_t[512];
  bool ok = true;
  while(ok && remaining){
    releaseRecordHeader rec;
    if(remaining < sizeof(rec) || releaseFile.read((uint8_t*)&rec, sizeof(rec)) != sizeof(rec)){ ok = false; break; }
    sha256.update((uint8_t*)&rec, sizeof(rec));
    remaining -= sizeof(rec);
    uint32_t padded = releasePadded(rec.len);
    if(memcmp(rec.file, "FILE", 4) != 0 || ! releaseNameValid(rec.name) || rec.len > remaining || padded > remaining){
      log("Updater: Release file format error.");
      ok = false;
      break;
    }
    if(strcasecmp(rec.name, "iotawatt.bin") == 0) binaryFound = true;
    remaining -= padded;
    while(padded){
      int chunk = MIN(padded, 512);
      if(releaseFile.read(buff, chunk) != chunk){ ok = false; break; }
      sha256.update(buff, chunk);
      padded -= chunk;
    }
  }
  delete[] buff;
  if(ok) sha256.finalize(sha, 32);
  return ok;
}

bool unpackUpdate(String version){
  String filePath = "download/" + version + ".bin";
  File releaseFile = SD.open((char*)filePath.c_str(), FILE_READ);
  if(! releaseFile){
    log("Updater: %s not found", filePath.c_str());
    return false;
  }
  const uint32_t signatureSize = 64;
  if(version.length() != 8 || releaseFile.size() < 16 + signatureSize){
    log("Updater: Update rejected, file too short or bad version.");
    releaseFile.close();
    return false;
  }
  uint32_t bodySize = releaseFile.size() - signatureSize;

        // Pass 1: structure and signature. Nothing is written.

  bool binaryFound = false;
  uint8_t sha[32];
  if( ! releaseCheck(releaseFile, bodySize, version.c_str(), sha, binaryFound)){
    releaseFile.close();
    return false;
  }
  uint8_t signature[64];
  releaseFile.seek(bodySize);
  if(releaseFile.read(signature, signatureSize) != (int)signatureSize){
    log("Updater: Update rejected, no signature.");
    releaseFile.close();
    return false;
  }
  uint8_t key[32];
  memcpy_P(key, publicKey, 32);
  if(! Ed25519::verify(signature, key, sha, 32)){
    log("Updater: Signature does not verify.");
    releaseFile.close();
    return false;
  }
  log("Updater: signature verified");

        // Pass 2: create the files (the content verified above).

  deleteRecursive(String(version));
  if( ! SD.mkdir(version.c_str())){
    log("Updater: Cannot create update directory");
    releaseFile.close();
    return false;
  }
  releaseFile.seek(16);
  uint32_t remaining = bodySize - 16;
  uint8_t* buff = new uint8_t[512];
  bool ok = true;
        // Every read and write is checked (S22): a short write (SD card full) must not leave a
        // truncated file staged, which copyUpdate() would install at the next boot.

  while(ok && remaining){
    releaseRecordHeader rec;
    if(releaseFile.read((uint8_t*)&rec, sizeof(rec)) != sizeof(rec)){ ok = false; break; }
    remaining -= sizeof(rec);
    bool iotawattBin = strcasecmp(rec.name, "iotawatt.bin") == 0;
    MD5Builder md5;
    if(iotawattBin) md5.begin();
    String outPath = version + "/" + rec.name;
    File outFile = SD.open((char*)outPath.c_str(), FILE_WRITE);
    if( ! outFile){
      log("Updater: unable to create file: %s", outPath.c_str());
      ok = false;
      break;
    }
    uint32_t fileSize = rec.len;
    uint32_t padded = releasePadded(rec.len);
    remaining -= padded;
    while(ok && padded){
      int chunk = MIN(padded, 512);
      if(releaseFile.read(buff, chunk) != chunk){ ok = false; break; }
      int data = MIN((uint32_t)chunk, fileSize);
      if(data){
        if(outFile.write(buff, data) != (size_t)data){ ok = false; break; }
        if(iotawattBin) md5.add(buff, data);
        fileSize -= data;
      }
      padded -= chunk;
    }
    if(ok && iotawattBin){
      md5.calculate();
      char md5Char[33];
      md5.getChars(md5Char);
      if(outFile.write((uint8_t*)md5Char, 32) != 32) ok = false;
    }
    outFile.close();
    if( ! ok) log("Updater: cannot write %s (SD card full?), update abandoned.", outPath.c_str());
  }
  delete[] buff;
  releaseFile.close();
  if( ! ok){
    deleteRecursive(String(version));
    return false;
  }
  return binaryFound;
}
