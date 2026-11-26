#ifndef releaseKey_h
#define releaseKey_h

        // The IoTaWatt Reimagined release key: the Ed25519 public key that official IoTaWatt Reimagined
        // releases are signed with (its private half is kept offline by the maintainer). A fork that
        // publishes its own releases builds with its own key instead:
        //   -D IOTAWATT_RELEASE_KEY=0x..,0x..,...   (32 bytes; scripts/make_release.py --gen-key prints it)

#ifndef IOTAWATT_RELEASE_KEY
#define IOTAWATT_RELEASE_KEY \
  0x9d,0xd9,0x61,0xd8,0x42,0xfd,0xfe,0x14,\
  0xdd,0x86,0x58,0x84,0x90,0x04,0x3d,0x8f,\
  0x3f,0x78,0x18,0x36,0x22,0x89,0x39,0x0d,\
  0xff,0x90,0xfa,0xc6,0x9d,0x85,0x96,0x7b
#endif

#endif
