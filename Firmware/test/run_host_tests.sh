#!/bin/bash
# Host tests for the security fixes, on a PC: copies the firmware files under test, with the stand-ins in
# test/hostsrc, into test/gen (not committed), then runs PlatformIO's native tests.
# Usage (from Firmware/): test/run_host_tests.sh [test_auth_security|test_query_security]
set -eu
cd "$(dirname "$0")/.."
rm -rf test/gen && mkdir -p test/gen && cp -r test/hostsrc/. test/gen/
for f in auth.cpp auth.h CSVquery.cpp CSVquery.h IotaLog.cpp IotaLog.h IotaScript.cpp IotaScript.h \
         IotaInputChannel.cpp IotaInputChannel.h integrator.h simSolar.h; do
  [ -f "IotaWatt/$f" ] && cp "IotaWatt/$f" test/gen/
done
# One pio run per suite: with -c, a second suite in the same run looks for the env in platformio.ini.
suites=("$@"); [ $# -gt 0 ] || suites=($(cd test && ls -d test_*))
failed=0
for t in "${suites[@]}"; do pio test -c platformio_hosttest.ini -e hosttest -f "$t" || failed=1; done
exit $failed
