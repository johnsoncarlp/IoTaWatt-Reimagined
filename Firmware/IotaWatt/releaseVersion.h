#ifndef releaseVersion_h
#define releaseVersion_h
#include <string.h>

        // A release version is "NN_NN_xx" (02_08_03, 02_09_d6): two digits, '_', two digits, '_', two
        // digits or lowercase letters. The version names the directory a release unpacks into and is
        // deleted beforehand, so nothing else (a system directory such as "iotawatt") may pass (S14).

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

        // Order of two valid versions: <0 when a is older than b, 0 the same, >0 newer (B104). NN_NN compares
        // as numbers (two digits each, so as text). The last field is a release when it's two digits (03_00_00,
        // 03_00_01) and a pre-release of NN_NN_00 when it has a letter (03_00_d7, 03_00_f2, 03_00_r1): every
        // pre-release is older than every release of the same NN_NN, and pre-releases compare as text
        // (d9 < e1 < f2 < r1 < r2). A plain strcmp put 03_00_00 before 03_00_r1, so 3.0.0 was refused as
        // "older" on a device running a release candidate.

inline bool releaseVersionIsPre(const char* v){
  return (v[6] >= 'a' && v[6] <= 'z') || (v[7] >= 'a' && v[7] <= 'z');
}

inline int releaseVersionCompare(const char* a, const char* b){
  int c = strncmp(a, b, 5);
  if(c) return c;
  bool aPre = releaseVersionIsPre(a), bPre = releaseVersionIsPre(b);
  if(aPre != bPre) return aPre ? -1 : 1;
  return strncmp(a + 6, b + 6, 2);
}

#endif
