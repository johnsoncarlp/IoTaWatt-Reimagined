#ifndef updater_h
#define updater_h

bool      checkUpdate();
bool      downloadUpdate(String version);
bool      installUpdate(String version);
bool      copyUpdate(String version);
bool      unpackUpdate(String version);          // official releases only (auto-updater)
bool      unpackLocalUpdate(String version);
int       releaseCleanup(const char* current);   // old release files and version directories (at boot)     // also local key / update-key HMAC (uploads)
bool      readUpdateKey(uint8_t* key);
long      getTablesVersion();
bool      tablesFileValid(const char* path, long expectedVersion);
bool      updateTablesFile();  

#endif