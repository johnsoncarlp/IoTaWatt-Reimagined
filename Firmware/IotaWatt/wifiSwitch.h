#ifndef wifiSwitch_h
#define wifiSwitch_h

/*******************************************************************************************************
 * Changing the Wi-Fi network of a working IoTaWatt (Tools → Wi-Fi), without the setup hotspot (F18)
 *
 * POST /wifi (admin) with the new ssid and password: the device keeps its current network and switches.
 * Connected to the new one within WIFI_SWITCH_TIMEOUT_S: it stays (and the new credentials are stored).
 * Not: it goes back to the old network, so a mistyped password doesn't leave it unreachable. Roaming
 * waits meanwhile. GET /wifi/scan lists nearby networks for the page (asynchronous: 202 while scanning).
 ******************************************************************************************************/

#include <stdint.h>
#include <string.h>

#define WIFI_SWITCH_TIMEOUT_S 60

// A network name of 1-32 bytes; a password empty (open network), 8-63 characters, or 64 hex digits
// (WPA2's limits). Pure (host tested).
inline bool wifiCredentialsValid(const char* ssid, const char* psk){
  if( ! ssid || ! psk) return false;
  size_t s = strlen(ssid), p = strlen(psk);
  if(s < 1 || s > 32) return false;
  if(p == 0) return true;
  if(p >= 8 && p <= 63) return true;
  if(p != 64) return false;
  for(size_t i = 0; i < 64; i++){
    char c = psk[i];
    if( ! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

enum wifiSwitchStep { wifiSwitchWaiting, wifiSwitchDone, wifiSwitchRevert };

// While switching: connected to the new network = done; out of time = go back. Pure (host tested).
inline wifiSwitchStep wifiSwitchCheck(uint32_t now, uint32_t started, bool connectedToNew){
  if(connectedToNew) return wifiSwitchDone;
  if(now - started >= WIFI_SWITCH_TIMEOUT_S) return wifiSwitchRevert;
  return wifiSwitchWaiting;
}

// Wait this long for a stored Wi-Fi network at boot (after power fail / no RTC) before opening
// the WiFiManager portal, giving routers time to come back up.
#define WIFI_BOOT_CONNECT_MS 30000UL

enum wifiBootAction { wifiBootWait, wifiBootConnected, wifiBootPortal };

inline wifiBootAction wifiBootCheck(bool connected, bool hasStoredSsid, uint32_t nowMs, uint32_t startMs){
  if(connected) return wifiBootConnected;
  if( ! hasStoredSsid) return wifiBootPortal;
  if((uint32_t)(nowMs - startMs) >= WIFI_BOOT_CONNECT_MS) return wifiBootPortal;
  return wifiBootWait;
}

// Stalled DHCP / unusable IP recovery (B151): associated with 0.0.0.0 or 169.254.x.x is unusable.
#define WIFI_NO_IP_RETRY_S 120U

inline bool wifiIpUsable(uint8_t a, uint8_t b, uint8_t c, uint8_t d){
  if((a | b | c | d) == 0) return false;
  if(a == 169 && b == 254) return false;
  return true;
}

inline bool wifiNoIpShouldRetry(uint32_t now, uint32_t noIpSince, uint32_t lastRetry){
  if( ! noIpSince) return false;
  if((uint32_t)(now - noIpSince) < WIFI_NO_IP_RETRY_S) return false;
  if(lastRetry && (uint32_t)(now - lastRetry) < WIFI_NO_IP_RETRY_S) return false;
  return true;
}

#ifndef IOTAWATT_HOST_TEST
#include <Arduino.h>
bool   wifiSwitchStart(const String& ssid, const String& psk);   // false if a switch is under way
bool   wifiSwitching();
String wifiScanJson();                  // the scan's networks as JSON, or "" while it runs (started if needed)
#endif

#endif
