#include <unity.h>
#include "TestHelpers.h"
#include "DigitalOut.h"
#include "Discovery.h"
#include "DS18B20Bus.h"
#include "Light.h"
#include "PilotWire.h"
#include "RollerShutter.h"

EventManager evtMgr;
const DiscoveryContext context = {"megamqtt_1234", "Mega \"1\"", "1.1", "Home"};
char topic[DISCOVERY_TOPIC_SIZE];
char payload[1536]; //same size as globalBuffer

void setUp() {}
void tearDown() {}

#define DEVICE_JSON "\"dev\":{\"ids\":\"megamqtt_1234\",\"name\":\"Mega \\\"1\\\"\",\"mdl\":\"MegaMQTT\",\"mf\":\"Domochip\",\"sw\":\"1.1\"}"

void assertDiscovery(HADevice &device, uint8_t index, const char *expectedTopic, const std::string &expectedPayload)
{
  TEST_ASSERT_EQUAL(DiscoveryOK, buildDiscovery(device, index, context, topic, payload, sizeof(payload)));
  TEST_ASSERT_EQUAL_STRING(expectedTopic, topic);
  TEST_ASSERT_EQUAL_STRING(expectedPayload.c_str(), payload);
}
void assertNoMoreEntity(HADevice &device, uint8_t index)
{
  TEST_ASSERT_EQUAL(DiscoveryNoMoreEntity, buildDiscovery(device, index, context, topic, payload, sizeof(payload)));
}
std::string common(const char *id)
{
  std::string i(id);
  return "\"uniq_id\":\"megamqtt_1234_" + i + "\",\"name\":\"" + i + "\",\"~\":\"Home/" + i + "\",\"avty_t\":\"Home/status\"," DEVICE_JSON "}";
}

void test_light_and_switch()
{
  const std::string onOff = R"({"cmd_t":"~/command","stat_t":"~/state","pl_on":"1","pl_off":"0",)";
  HADevice &light = *createDevice<Light>(R"({"id":"L0","pins":[2,3]})", evtMgr);
  assertDiscovery(light, 0, "homeassistant/light/megamqtt_1234/L0/config", onOff + common("L0"));
  assertNoMoreEntity(light, 1);
  HADevice &out = *createDevice<DigitalOut>(R"({"id":"D0","pin":4})", evtMgr);
  assertDiscovery(out, 0, "homeassistant/switch/megamqtt_1234/D0/config", onOff + common("D0"));
  assertNoMoreEntity(out, 1);
}

void test_cover()
{
  HADevice &rs = *createDevice<RollerShutter>(R"({"id":"R0","pins":[5,6,7,8],"travelTime":10})", evtMgr);
  assertDiscovery(rs, 0, "homeassistant/cover/megamqtt_1234/R0/config",
                  R"({"dev_cla":"shutter","cmd_t":"~/command","pl_open":"100","pl_cls":"0","pl_stop":"s","pos_t":"~/state","set_pos_t":"~/command",)" + common("R0"));
}

void test_select()
{
  HADevice &pw = *createDevice<PilotWire>(R"({"id":"PW0","pins":[9,11]})", evtMgr);
  TEST_ASSERT_EQUAL(DiscoveryOK, buildDiscovery(pw, 0, context, topic, payload, sizeof(payload)));
  TEST_ASSERT_EQUAL_STRING("homeassistant/select/megamqtt_1234/PW0/config", topic);
  TEST_ASSERT_NOT_NULL(strstr(payload, R"("ops":["Arrêt","Hors gel","Eco","Confort"])"));
}

void test_temperature_sensors()
{
  OneWire::sensors.clear();
  for (uint8_t family : {0x28, 0x01, 0x10}) //0x01 is not a temperature sensor
  {
    MockSensor s = {{family, 0xAB, 0, 0, 0, 0, 0, 0}, {0}, false};
    s.rom[7] = OneWire::crc8(s.rom, 7);
    OneWire::sensors.push_back(s);
  }
  HADevice &bus = *createDevice<DS18B20Bus>(R"({"id":"T0","pin":12})", evtMgr);
  for (uint8_t i = 0; i < 2; i++)
  {
    const MockSensor &sensor = OneWire::sensors[i ? 2 : 0];
    char rom[17];
    snprintf(rom, sizeof(rom), "%02xab0000000000%02x", sensor.rom[0], sensor.rom[7]);
    std::string r(rom);
    assertDiscovery(bus, i, ("homeassistant/sensor/megamqtt_1234/T0_" + r + "/config").c_str(),
                    "{\"stat_t\":\"~/temperatures/" + r + "/temperature\",\"dev_cla\":\"temperature\",\"stat_cla\":\"measurement\",\"unit_of_meas\":\"°C\",\"exp_aft\":180,"
                    "\"uniq_id\":\"megamqtt_1234_T0_" + r + "\",\"name\":\"T0 " + r + "\",\"~\":\"Home/T0\",\"avty_t\":\"Home/status\"," DEVICE_JSON "}");
  }
  assertNoMoreEntity(bus, 2);
}

void test_special_characters_in_id()
{
  HADevice &out = *createDevice<DigitalOut>(R"({"id":"a b\"é","pin":13})", evtMgr);
  TEST_ASSERT_EQUAL(DiscoveryOK, buildDiscovery(out, 0, context, topic, payload, sizeof(payload)));
  TEST_ASSERT_EQUAL_STRING("homeassistant/switch/megamqtt_1234/a_20b_22_c3_a9/config", topic);
  TEST_ASSERT_NOT_NULL(strstr(payload, R"("name":"a b\"é")"));
}

void test_limits()
{
  HADevice &longest = *createDevice<DigitalOut>(R"({"id":"                ","pin":14})", evtMgr);
  const DiscoveryContext longContext = {"megamqtt_deadbeef1234", "ABCDEFGHIJKLMNOP", "1.1", "ABCDEFGHIJKLMNOP"};
  TEST_ASSERT_EQUAL(DiscoveryOK, buildDiscovery(longest, 0, longContext, topic, payload, sizeof(payload)));
  TEST_ASSERT_EQUAL(DiscoveryTooBig, buildDiscovery(longest, 0, longContext, topic, payload, 100));
  HADevice &rejected = *createDevice<DigitalOut>(R"({"id":"X","pin":14})", evtMgr);
  assertNoMoreEntity(rejected, 0);
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_light_and_switch);
  RUN_TEST(test_cover);
  RUN_TEST(test_select);
  RUN_TEST(test_temperature_sensors);
  RUN_TEST(test_special_characters_in_id);
  RUN_TEST(test_limits);
  return UNITY_END();
}
