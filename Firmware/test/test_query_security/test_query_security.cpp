// Host tests for CSVquery.cpp (/query) with the real IotaLog and IotaScript, on a synthetic one-day log,
// run on a PC by run_host_tests.sh: a baseline hourly query; report item S33 (the select= column count is
// bounded: 400 columns refused, 64 work); S34 (missing=skip over years with no data yields). On master
// cbba324 the S33 and S34 cases fail; with the fixes all pass.
#include <unity.h>
#include "../gen/IotaWatt.h"
#include "../gen/query_host.h"
#include "../gen/IotaLog.cpp"
#include "../gen/IotaScript.cpp"
#include "../gen/CSVquery.cpp"
static uint32_t T0;
static double wattsAt(uint32_t t){ return 100.0 * (1 + ((t - T0) / 3600) % 24); }
static void buildLog(){
  SD.reset();
  Current_log.begin("/iotawatt/iotalog.log");
  IotaLogRecord r; double wh = 0, vh = 0, hours = 0;
  for(uint32_t t = T0; t <= T0 + 86400; t += 5){
    if(t > T0){ double dh = 5.0 / 3600; hours += dh; wh += wattsAt(t - 5) * dh; vh += 120.0 * dh; }
    r.UNIXtime = t; r.logHours = hours;
    r.accum1[0] = vh; r.accum1[1] = wh; r.accum2[1] = wh / 0.8;
    Current_log.write(&r);
  }
}
void setUp(void){ server.args.clear(); hostMillis = 1000; hostUTC = T0 + 86400; }
void tearDown(void){}
static std::string run(CSVquery& q){
  std::string out; uint8_t buf[1440]; size_t n; int guard = 0;
  while((n = q.readResult(buf, sizeof buf)) && guard++ < 20000){ out.append((char*)buf, n); hostMillis += 10; }
  TEST_ASSERT_TRUE_MESSAGE(guard < 20000, "readResult did not terminate");
  return out;
}
static std::string query(std::initializer_list<std::pair<const char*, std::string>> a, bool expectOk = true){
  server.args.clear(); for(auto& kv : a) server.args[kv.first] = kv.second;
  CSVquery q; bool ok = q.setup();
  TEST_ASSERT_EQUAL_MESSAGE(expectOk, ok, q.failReason().c_str());
  return ok ? run(q) : std::string("FAIL:") + q.failReason().c_str();
}
static std::string U(uint32_t t){ return std::to_string(t); }
static void test_baseline_hourly(void){
  std::string out = query({{"select", "[time.utc.unix,Main.watts]"}, {"begin", U(T0)}, {"end", U(T0 + 7200)}, {"group", "1h"}, {"format", "csv"}});
  TEST_ASSERT_TRUE_MESSAGE(out.find(U(T0) + ", 100") != std::string::npos, out.c_str());
  TEST_ASSERT_TRUE_MESSAGE(out.find(U(T0 + 3600) + ", 200") != std::string::npos, out.c_str());
}
static void test_S33_column_count_bounded(void){
  std::string many = "["; for(int i = 0; i < 400; i++) many += i ? ",time" : "time"; many += "]";
  std::string r = query({{"select", many}, {"begin", U(T0)}, {"end", U(T0 + 3600)}, {"group", "1h"}}, false);
  TEST_ASSERT_TRUE_MESSAGE(r.find("FAIL:") == 0, "400 columns were accepted");
  std::string ok = "["; for(int i = 0; i < 64; i++) ok += i ? ",Main.watts" : "time"; ok += "]";
  query({{"select", ok}, {"begin", U(T0)}, {"end", U(T0 + 3600)}, {"group", "1h"}});
}
static void test_S34_skip_over_empty_range_yields(void){
  hostYields = 0;
  query({{"select", "[time,Main.watts]"}, {"begin", U(T0 - 8 * 365 * 86400)}, {"end", U(T0 + 86400)}, {"group", "1d"},
         {"missing", "skip"}, {"format", "json"}});
  TEST_ASSERT_TRUE_MESSAGE(hostYields >= 8 * 365 / 256 - 1, "the query skipped years of groups without yielding");
}
int main(int, char**){
  setenv("TZ", "UTC", 1); tzset();
  struct tm t{}; t.tm_year = 2026 - 1900; t.tm_mon = 10; t.tm_mday = 23; T0 = (uint32_t)timegm(&t);
  bobQuerySetup(); buildLog();
  UNITY_BEGIN();
  RUN_TEST(test_baseline_hourly);
  RUN_TEST(test_S33_column_count_bounded);
  RUN_TEST(test_S34_skip_over_empty_range_yields);
  return UNITY_END();
}
