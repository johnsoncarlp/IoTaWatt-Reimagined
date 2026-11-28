// Integrators (integrator.cpp): configuration and lifecycle with the real class, on the uploader
// stand-ins (scheduler, SD card, logs).
#include <unity.h>
#include <new>
#define IOTAWATT_HOST_INTEGRATOR
#include "host_uploader_deps.h"
#include "IotaLog.cpp"
#include "IotaScript.cpp"
#include "timeRules.cpp"
#include "utilities.cpp"
#define IOTA_INTEGRATIONS_DIR "/iotawatt/integrations/"
#include "integrator.cpp"

static long arrays = 0;                          // live new[] allocations
void* operator new[](size_t n){ arrays++; void* p = malloc(n ? n : 1); if( ! p) throw std::bad_alloc(); return p; }
void  operator delete[](void* p) noexcept { if(p){ arrays--; free(p); } }
void  operator delete[](void* p, size_t) noexcept { if(p){ arrays--; free(p); } }

void setUp(void){ hostServices.clear(); hostLog.clear(); }
void tearDown(void){}

// D3: config() on an integrator that already exists (every config save) leaked its old name, and a
// save before its service first ran started a second service on the same object.
static void test_reconfig_no_leak_no_second_service(void){
  Script s("Net", "Wh", "@1");
  integrator* in = new integrator();
  TEST_ASSERT_TRUE(in->config(&s));
  size_t services = hostServices.size();
  long before = arrays;
  for(int i = 0; i < 10; i++) TEST_ASSERT_TRUE(in->config(&s));
  TEST_ASSERT_EQUAL_INT_MESSAGE(before, arrays, "config() leaked the old name");
  TEST_ASSERT_EQUAL_INT_MESSAGE((int)services, (int)hostServices.size(), "config() started another service");
  delete in;
  for(auto* b : hostServices) delete b;
  hostServices.clear();
}

int main(int, char**){
  UNITY_BEGIN();
  RUN_TEST(test_reconfig_no_leak_no_second_service);
  return UNITY_END();
}
