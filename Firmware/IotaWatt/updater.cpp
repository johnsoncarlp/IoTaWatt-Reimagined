#include "IotaWatt.h"
#include "releaseVersion.h"

bool   unpackUpdate(String updateVersion);

static const char updateURL_P[] PROGMEM = IOTA_UPDATE_HOST;
static const char updatePath_P[] = IOTA_VERSIONS_PATH;

/*************************************************************************************************
 * 
 *          updater - Service to check and update firmware
 * 
 *************************************************************************************************/
uint32_t updater(struct serviceBlock* _serviceBlock) {
  enum states {initialize, checkAutoUpdate, getVersion, waitVersion, createFile, download, waitDownload, install, getTable, waitTable};
  static states state = initialize;
  static asyncHTTPrequest* request = nullptr;
  static String updateVersion;
  static File releaseFile;
  static bool upToDate = false;
  static bool parseError = false;
  static int checkResponse = 0;
  static char* _updateClass = nullptr;
  static uint32_t lastVersionCheck = 0;
  static long latestTableVersion = -1;
  static uint32_t HTTPtoken = 0;

  trace(T_UPDATE,0); 
  if( ! WiFi.isConnected()){
    return UTCtime() + 1;
  }

  switch(state){

    case initialize: {
      trace(T_UPDATE,1);
      if( ! updateClass){
        updateClass = charstar("NONE");
      } 
      log("Updater: service started. Auto-update class is %s", updateClass);
      _updateClass = charstar(updateClass);
      tableVersion = getTablesVersion();
      state = checkAutoUpdate;
      return 1;
    }

    case checkAutoUpdate: {
      trace(T_UPDATE,2); 
      if( ! updateClass){
        updateClass = charstar("NONE");
      }
      if(strcmp(updateClass, _updateClass) != 0){
        delete[] _updateClass;
        _updateClass = charstar(updateClass);
        log("Updater: Auto-update class changed to %s", _updateClass);
        if (strcmp(updateClass, "NONE") != 0){
          lastVersionCheck = 0;
          upToDate = false;
          state = getVersion;
          return 1;
        }
      }
      else if (strcmp(_updateClass, "NONE") != 0 && UTCtime() - lastVersionCheck > updaterServiceInterval){
        lastVersionCheck = UTCtime();
        state = getVersion;
        return 1;
      }
      return UTCtime() + 7;
    }

    case getVersion: {
      trace(T_UPDATE,3); 
      if( ! WiFi.isConnected()){
        return UTCtime() + 1;
      }
      HTTPtoken = HTTPreserve(T_UPDATE);
      if( ! HTTPtoken){
        return UTCtime() + 1;
      }
      if( ! request){
        request = new asyncHTTPrequest;
      }
      request->setDebug(false);
      String URL(FPSTR(updateURL_P));
      URL += FPSTR(updatePath_P);
      if( ! request->open("GET", URL.c_str())){
        HTTPrelease(HTTPtoken);
        return UTCtime() + 60;
      }
      request->setTimeout(10);
      if( ! request->send()){
        request->abort();
        HTTPrelease(HTTPtoken);;
        return UTCtime() + 60;
      }
      state = waitVersion;
      return 1;
    }

    case waitVersion: {
      trace(T_UPDATE,4); 
      if(request->readyState() != 4){
        return UTCtime() + 1;
      }
      HTTPrelease(HTTPtoken);
      int responseCode = request->responseHTTPcode();
      String responseText = request->responseText();
      delete request;
      request = nullptr;

          // Handle error response

      if(responseCode != 200){
        if( responseCode != checkResponse){
          log("Updater: Invalid response from server. HTTPcode: %d", responseCode);
        }
        checkResponse = responseCode;
        state = checkAutoUpdate;
        if(responseCode == 403){
          lastVersionCheck = UTCtime();
        }
        return UTCtime() + 301;
      }
      DynamicJsonBuffer Json;
      JsonObject& response = Json.parseObject(responseText);
      if( ! response.success()){
        if(!parseError){
          log("Updater: could not parse versions.json file.");
        }
        parseError = true;
        state = checkAutoUpdate;
        lastVersionCheck = UTCtime();
        return 1;
      }
      parseError = false;

      // Check for "classes" object

      JsonObject& classes = response[F("classes")];
      if( ! classes.success()){
        if(!parseError){
          log("Updater: versions.json is invalid.");
        }
        parseError = true;
        state = checkAutoUpdate;
        lastVersionCheck = UTCtime();
        return 1;
      }      

            // Check if response contains the configured auto-update class

      if(classes.containsKey(updateClass)){
        updateVersion = classes[updateClass].as<char*>();
        if( ! releaseVersionValid(updateVersion.c_str())){        // it becomes a path: download/<version>.bin, /<version>/
          log("Updater: versions.json names an invalid version.");
          upToDate = true;
        }
        else if(updateVersion.equals(IOTAWATT_VERSION)){
          if( ! upToDate){
            log("Updater: Auto-update is current for class %s.", updateClass);
            upToDate = true;
          }
        }
        else {
          log("Updater: Update from %s to %s", IOTAWATT_VERSION, updateVersion.c_str());
          state = createFile;
          return 1;
        }
      }
      else {
        log("Updater: Unrecognized auto-update class %s.", updateClass);
        upToDate = true;
      }

            // Check tables file version

            // Tables come over plain HTTP, unsigned: checked before use (tablesFileValid).
      if(response.containsKey(F("tables"))){
        latestTableVersion = parseSemanticVersion(response[F("tables")].as<char *>());
        if (latestTableVersion > tableVersion){
          log("Updater: update tables from %s to %s", displaySemanticVersion(tableVersion).c_str(), displaySemanticVersion(latestTableVersion).c_str());
          state = getTable;
          return 1;
        }
      }

      state = checkAutoUpdate;
      lastVersionCheck = UTCtime();
      return 1;
    }

    case createFile: {
      trace(T_UPDATE,5); 
      log("Updater: download %s", updateVersion.c_str());
      String filePath = "download/" + updateVersion + ".bin";
      deleteRecursive(filePath);
      releaseFile = SD.open(filePath.c_str(), FILE_WRITE);
      if(! releaseFile){
        log("Updater: Cannot create download file.");
        state = checkAutoUpdate;
        return UTCtime() + 60;
      }
      state = download;
      return 1;
    }
      
    case download: {
      trace(T_UPDATE,6);   
      if( ! WiFi.isConnected()){
        return UTCtime() + 1;
      }
      HTTPtoken = HTTPreserve(T_UPDATE, true);
      if( ! HTTPtoken){
        return UTCtime() + 1;
      }
      if( ! request){
        request = new asyncHTTPrequest;
      }
      String URL = String(FPSTR(updateURL_P)) + String(F(IOTA_VERSIONS_DIR)) + updateVersion + ".bin";
      request->setDebug(false);
      trace(T_UPDATE,6);   
      if( ! request->open("GET", URL.c_str())){
        log("Updater: Cannot GET %s.", URL.c_str());
        HTTPrelease(HTTPtoken);
        state = checkAutoUpdate;
        lastVersionCheck = UTCtime();
        return 1;
      }
      trace(T_UPDATE,6);   
      request->setTimeout(5);
      request->onData([](void* arg, asyncHTTPrequest* request, size_t available){
        uint8_t *buf = new uint8_t[500];
        while(request->available()){
          size_t read = request->responseRead(buf, 500);
          releaseFile.write(buf, read);
        }
        delete[] buf;
        });
      request->send();

          // Writing to the SD in async handler can cause problems. If we return
          // and keep sampling, the onData handler could interupt another service
          // in the middle of SDcard work.  So we will go synchronous here and wait
          // for the entire update blob to be transfered and written to SD.
          // Takes about 5-10 seconds.

      setLedCycle(LED_UPDATING);
      while(request->readyState() != 4){
        yield();
      }
      trace(T_UPDATE,6);   
      endLedCycle();
      HTTPrelease(HTTPtoken);
      size_t fileSize = releaseFile.size();
      releaseFile.close();
      trace(T_UPDATE,6);   
      if(request->responseHTTPcode() != 200){
        log("Updater: Download failed HTTPcode %d", request->responseHTTPcode());
        delete request;
        request = nullptr;
        String filePath = "download/" + updateVersion + ".bin";
        deleteRecursive(filePath);
        state = checkAutoUpdate;
        lastVersionCheck = UTCtime();
        return 1;
      }
      log("Updater: Release downloaded %dms, size %d", request->elapsedTime(), fileSize);
      releaseFile.close();
      delete request;
      request = nullptr;
      state = install;
      return 1;
    }

    case install: {
      trace(T_UPDATE,7); 
      if(unpackUpdate(updateVersion)){
        if(installUpdate(updateVersion)){
          log ("Updater: Firmware updated, restarting.");
          delay(500);
          ESP.restart();
        }
      }
      state = checkAutoUpdate;
    }

    case getTable: {
      trace(T_UPDATE,10); 
      if( ! WiFi.isConnected()){
        return UTCtime() + 1;
      }
      HTTPtoken = HTTPreserve(T_UPDATE);
      if( ! HTTPtoken){
        return 250;
      }
      if( ! request){
        request = new asyncHTTPrequest;
      }
      String URL(FPSTR(IOTA_UPDATE_HOST));
      URL += F(IOTA_TABLE_DIR);
      URL += displaySemanticVersion(latestTableVersion);
      URL += ".txt";
      request->setDebug(false);
      if( ! request->open("GET", URL.c_str())){
        HTTPrelease(HTTPtoken);
        return UTCtime() + 60;
      }
      request->setTimeout(10);
      if( ! request->send()){
        request->abort();
        HTTPrelease(HTTPtoken);;
        return UTCtime() + 60;
      }
      state = waitTable;
      return 1;
    }

    case waitTable: {
      trace(T_UPDATE,20); 
      if(request->readyState() != 4){
        return 250;
      }
      HTTPrelease(HTTPtoken);
      int responseCode = request->responseHTTPcode();

          // Handle response

      if(responseCode == 200){
        if(SD.exists(F(IOTA_NEW_TABLE_PATH))) SD.remove(F(IOTA_NEW_TABLE_PATH));
        File tableFile = SD.open(F(IOTA_NEW_TABLE_PATH), FILE_WRITE);
        if(!tableFile){
          return false;
        }
        uint8_t buf[512];
        uint32_t total = 0;
        while(request->available()){
          int len = request->responseRead(buf, 512);
          total += len;
          if(total > 32768) break;                    // no larger than a valid tables file (checked below)
          tableFile.write(buf, len);
        }
        tableFile.close();
        if( ! tablesFileValid(IOTA_NEW_TABLE_PATH, latestTableVersion)){
          log("Updater: downloaded tables rejected (not a valid tables file for %s).", displaySemanticVersion(latestTableVersion).c_str());
          SD.remove(F(IOTA_NEW_TABLE_PATH));
          delete request;
          request = nullptr;
          lastVersionCheck = UTCtime();
          state = checkAutoUpdate;
          return UTCtime() + 60;
        }
        SD.remove(F(IOTA_TABLE_PATH));
        SDFS.rename(F(IOTA_NEW_TABLE_PATH), F(IOTA_TABLE_PATH));
        tableVersion = getTablesVersion();
      }
      delete request;
      request = nullptr;
      lastVersionCheck = UTCtime();
      state = checkAutoUpdate;
      return 100;
    }
  }
  return UTCtime() + 1;
}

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
 * Nothing is written until the whole file has been checked: pass 1 validates the structure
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
  if( ! releaseVersionValid(version.c_str()) || releaseFile.size() < 16 + signatureSize){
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
        // Every read and write is checked: a short write (SD card full) must not leave a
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

/***********************************************************************************************************
 * bool installUpdate(String version)
 * 
 * Install the update in the directory "version".
 * Directory contains the ESP8266 binary "iotawatt.bin" with an md5 hash appended.
 * After binary is successfully updated, the ESP is restarted.
 * Upon restart, any files remaining in the update directory are 
 * placed in the SD root directory, replacing any pre-existing version.
 * 
 **********************************************************************************************************/

bool installUpdate(String version){
  UpdaterClass update;
  File inFile;
  String inPath = version + "/iotawatt.bin";
  inFile = SD.open((char*)inPath.c_str());
  if( ! inFile) return false;
  uint32_t inLen = inFile.size() - 32;
  update.begin(inLen);
  int buffSize = 512;
  uint8_t* buff = new uint8_t[buffSize];
  while(inLen){
    int chunk = MIN(inLen, buffSize);
    inFile.read(buff, chunk);
    update.write(buff, chunk);
    inLen -= chunk;
  }
  inFile.read(buff,32);
  update.setMD5((char*)buff);
  delete[] buff;
  if( ! update.end()){
    int error = update.getError();
    xbuf errorMsg;
    update.printError(errorMsg);
    log("Updater: %s", errorMsg.readStringUntil('\r').c_str());
    log("Updater: update failed");
    return false; 
  }
  SD.remove((char*)inPath.c_str());
  log("Updater: firmware upgraded to version %s", version.c_str());
  return true;
}

/************************************************************************************************************
 * bool copyUpdate(String version)
 * 
 * Copy release files staged in the update directory to the SD root.
 * Delete the files as they are copied and delete the directory when complete.
 * 
 ***********************************************************************************************************/

bool copyUpdate(String version){
  File updtDir = SD.open((char*)version.c_str());
  if( ! updtDir) return false;
  if( ! updtDir.isDirectory()){
    updtDir.close();
    SD.remove((char*)version.c_str());
    return false;
  }
  log("Updater: Installing update files for version %s", version.c_str());
  int buffSize = 512;
  uint8_t* buff = new uint8_t [buffSize];
  File inFile;
  while(inFile = updtDir.openNextFile()){
    if(strcmp_ci(inFile.name(),"config.txt") == 0 && SD.exists(inFile.name())){
      inFile.close();
      continue;
    }
    log("Updater: Installing %s", inFile.name());
    SD.remove(inFile.name());
    File outFile = SD.open(inFile.name(), FILE_WRITE);
    uint32_t fileSize = inFile.size();
    while(fileSize){
      int chunk = MIN(fileSize, buffSize);
      inFile.read(buff, chunk);
      outFile.write(buff, chunk);
      fileSize -= chunk;
    }
    inFile.close();
    outFile.close();
  }
  delete[] buff;
  log("Updater: Installation complete.");
  deleteRecursive(version);
  return true;
}

void printHex(uint8_t* data, size_t len){
  const char* hexchars = "0123456789abcdef";
  for(int i=0; i<len; i+=16){
    for(int j=i; j<(i+16); j++){
      if(j < len){
        Serial.print(hexchars[*data >> 4]);
        Serial.print(hexchars[*data++ & 0x0f]);
      }
      if((j % 4) == 3) Serial.print(" ");
    }
    Serial.println();
  }
}

        // A tables file is a JSON object of at most 32 KB with the expected version and the VT and CT
        // model lists (checked from a depth-1 summary, so the whole file isn't parsed into memory).

bool tablesFileValid(const char* path, long expectedVersion){
  File tableFile = SD.open(path, FILE_READ);
  if( ! tableFile) return false;
  if(tableFile.size() == 0 || tableFile.size() > 32768){
    tableFile.close();
    return false;
  }
  String summary = JsonSummary(tableFile, 1);
  tableFile.close();
  DynamicJsonBuffer Json;
  JsonObject& table = Json.parseObject(summary);
  if( ! table.success() || ! table[F("version")].is<const char*>()) return false;
  if(parseSemanticVersion(table[F("version")].as<const char*>()) != expectedVersion) return false;
  return table[F("VT")].is<JsonArray&>() && table[F("CT")].is<JsonArray&>();
}

long getTablesVersion(){
  File tableFile;
  tableFile = SD.open(F(IOTA_TABLE_PATH), FILE_READ);
  if(!tableFile){
    return -1;
  }
  DynamicJsonBuffer Json;
  String tableSummary = JsonSummary(tableFile, 1);
  JsonObject& table = Json.parseObject(tableSummary);
  tableFile.close();

  if (!table.success()) {
    log("Table file parse failed.");
    return -1;
  }
  JsonObject &version = table[F("version")];
  if(table.containsKey(F("version"))){
    return parseSemanticVersion(table[F("version")].as<char*>());
  }
  return -1;
}



