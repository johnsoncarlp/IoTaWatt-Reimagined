#pragma once

struct authSession {
    authSession*    next;
    IPAddress       IP;
    uint32_t        lastUsed;
    uint32_t        nc[4];
    uint8_t         nonce[16];
    bool            authenticated;      // a login with this nonce succeeded
    authSession()
        :next(nullptr)
        ,lastUsed(0)
        ,nc{0,0,0,0}
        ,authenticated(false)
        {}
    ~authSession(){}
};

enum authLevel {authAdmin, authUser, authNone};

bool auth(authLevel);
void requestAuth();
String extractParam(String& authReq,const String& param,const char delimit = '"');
authSession* newAuthSession();
authSession* getAuthSession(const char* nonce, const char* nc);
void  purgeAuthSessions();
void  getNonce(uint8_t* nonce);
String calcH1(const char* username, const char* realm, const char* password);
bool authSavePwds();
extern char* authRealm;             // the device name the stored password hashes were made with (B144)
void authLoadPwds();
int authCount();
