#ifndef releaseVersion_h
#define releaseVersion_h
#include <string.h>

        // A release version is "NN_NN_xx" (02_08_03, 02_08_04): two digits, '_', two digits, '_', two
        // digits or lowercase letters. The version names the directory a release unpacks into and is
        // deleted beforehand, so nothing else (a system directory such as "iotawatt") may pass. 

inline bool releaseVersionValid(const char* v){
  if( ! v) return false;
  for(int i = 0; i < 8; i++){
    char c = v[i];
    bool ok;
    if(i == 2 || i == 5) ok = c == '_';
    else if(i < 5) ok = c >= '0' && c <= '9';
    else ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
    if( ! ok) return false;
  }
  return v[8] == 0;
}

#endif
