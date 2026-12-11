# Host tests for the security fixes

These tests run parts of the firmware on a PC (Linux or macOS with [PlatformIO](https://platformio.org)),
under AddressSanitizer and UndefinedBehaviorSanitizer. They don't change the firmware build: the device
build compiles only `IotaWatt/`.

    cd Firmware
    test/run_host_tests.sh                       # all suites
    test/run_host_tests.sh test_auth_security    # one suite

`run_host_tests.sh` copies the files under test from `IotaWatt/` into `test/gen/` next to the stand-ins in
`test/hostsrc/` (a small `IotaWatt.h` with a fake web server and the globals the files use), so the tests
always run against the code checked out.

| Suite | Code | Report items |
|---|---|---|
| `test_auth_security` | `auth.cpp` | S1, S8, S21, S26 (and that browser and Home Assistant logins still work) |
| `test_query_security` | `CSVquery.cpp`, `IotaLog.cpp`, `IotaScript.cpp` | S33, S34 (and a baseline query with known values) |

On master `cbba324` the report items' cases fail (S1 crashes); with the fixes on this branch they all pass.
The other fixes (web server, updater, graphs, uploaders, pages) are checked by building with
`platformio.ini`'s `iotawatt` environment and by review; testing them on a PC would need much more of the
firmware's environment.

`test/shim/` holds the PC stand-ins for Arduino `String`, MD5, the SD card and `xbuf`, from
[IoTaWatt Reimagined](https://github.com/johnsoncarlp/IoTaWatt-Reimagined) (GPL-3.0, as this repository).
