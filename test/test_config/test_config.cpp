#include <unity.h>
#include "TestHelpers.h"
#include "ConfigCheck.h"

void setUp() {}
void tearDown() {}

//return the problem found in a configuration, or OK
std::string check(const std::string &json)
{
  DynamicJsonDocument doc(4096);
  TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, json), json.c_str());
  char error[CONFIG_ERROR_SIZE];
  return checkConfig(doc.as<JsonVariantConst>(), error) ? "OK" : error;
}
std::string checkSystem(const char *system) { return check(std::string("{\"System\":") + system + ",\"MQTT\":{\"hostname\":\"h\"}}"); }
std::string checkMqtt(const char *mqtt) { return check(std::string("{\"System\":{\"name\":\"n\"},\"MQTT\":") + mqtt + "}"); }
std::string checkDevices(const char *devices) { return check(std::string("{\"System\":{\"name\":\"n\"},\"MQTT\":{\"hostname\":\"h\"},\"HADevices\":") + devices + "}"); }

#define ASSERT_CHECK(expected, result) TEST_ASSERT_EQUAL_STRING(expected, (result).c_str())

void test_readme_example()
{
  ASSERT_CHECK("OK", check(R"({"System":{"name":"MegaMQTT1","ip":"192.168.1.176"},
    "MQTT":{"hostname":"192.168.1.19","port":1883,"username":"","password":"","baseTopic":"MegaMQTT"},
    "HADevices":[
      {"type":"RollerShutter","id":"VR0","pins":[22,23,24,25],"travelTime":30,"invert":true},
      {"type":"RollerShutter","id":"VR1","pins":[26,27,28,29],"travelTime":35,"velux":true},
      {"type":"Light","id":"L0","pins":[2,11],"pushbutton":false},
      {"type":"DS18B20Bus","id":"DSB0","pin":3},
      {"type":"PilotWire","id":"PW0","pins":[30,31]},
      {"type":"DigitalOut","id":"D0","pin":13}]})"));
}

void test_system()
{
  const char *nameError = "System/name must contain 1 to 16 characters";
  const char *ipError = "System/ip is not a valid IP address";
  ASSERT_CHECK("OK", checkSystem(R"({"name":"ABCDEFGHIJKLMNOP","ip":""})"));
  ASSERT_CHECK(nameError, check("{}"));
  ASSERT_CHECK(nameError, checkSystem(R"({"name":""})"));
  ASSERT_CHECK(nameError, checkSystem(R"({"name":"ABCDEFGHIJKLMNOPQ"})"));
  for (const char *ip : {"1.2.3", "1.2.3.256", "1.2.3.4.5", "1.2.3.4 ", "a.b.c.d", "1..2.3"})
    ASSERT_CHECK(ipError, checkSystem((std::string("{\"name\":\"n\",\"ip\":\"") + ip + "\"}").c_str()));
  ASSERT_CHECK(ipError, checkSystem(R"({"name":"n","ip":12})"));
}

void test_mqtt()
{
  ASSERT_CHECK("MQTT/hostname must contain 1 to 32 characters", checkMqtt("{}"));
  ASSERT_CHECK("OK", checkMqtt(R"({"hostname":"h","port":65535})"));
  ASSERT_CHECK("MQTT/port must be between 1 and 65535", checkMqtt(R"({"hostname":"h","port":65536})"));
  ASSERT_CHECK("MQTT/port must be between 1 and 65535", checkMqtt(R"({"hostname":"h","port":"1883"})"));
  ASSERT_CHECK("MQTT/username is limited to 16 characters", checkMqtt(R"({"hostname":"h","username":"ABCDEFGHIJKLMNOPQ"})"));
  ASSERT_CHECK("MQTT/password is limited to 16 characters", checkMqtt(R"({"hostname":"h","password":"ABCDEFGHIJKLMNOPQ"})"));
  ASSERT_CHECK("MQTT/baseTopic is limited to 16 characters", checkMqtt(R"({"hostname":"h","baseTopic":"ABCDEFGHIJKLMNOPQ"})"));
}

void test_mqtt_discovery()
{
  ASSERT_CHECK("OK", checkMqtt(R"({"hostname":"h","discovery":false})"));
  ASSERT_CHECK("MQTT/discovery must be true or false", checkMqtt(R"({"hostname":"h","discovery":1})"));
}

void test_devices()
{
  ASSERT_CHECK("OK", checkDevices("[]"));
  ASSERT_CHECK("HADevices must be a list", checkDevices("{}"));
  ASSERT_CHECK("HADevice 1 : id must contain 1 to 16 characters without / + #", checkDevices(R"([{"type":"Light","pins":[2,3]}])"));
  ASSERT_CHECK("HADevice A : id already used", checkDevices(R"([{"type":"DigitalOut","id":"A","pin":2},{"type":"DigitalOut","id":"A","pin":3}])"));
  ASSERT_CHECK("HADevice A : type is missing", checkDevices(R"([{"id":"A","pin":2}])"));
  ASSERT_CHECK("HADevice A : unknown type", checkDevices(R"([{"type":"light","id":"A","pins":[2,3]}])"));
  ASSERT_CHECK("HADevice A : invert, velux and pushbutton must be true or false", checkDevices(R"([{"type":"DigitalOut","id":"A","pin":2,"invert":"true"}])"));
  for (const char *travelTime : {"0", "256", "-1", "\"30\"", "null"})
    ASSERT_CHECK("HADevice A : travelTime must be between 1 and 255", checkDevices((std::string(R"([{"type":"RollerShutter","id":"A","pins":[2,3,4,5],"travelTime":)") + travelTime + "}]").c_str()));
}

void test_pins()
{
  const char *error = "HADevice A : pins missing, not usable or already used";
  for (const char *pin : {"0", "1", "10", "50", "53", "54", "258", "-1", "\"2\"", "null"})
    ASSERT_CHECK(error, checkDevices((std::string(R"([{"type":"DigitalOut","id":"A","pin":)") + pin + "}]").c_str()));
  ASSERT_CHECK(error, checkDevices(R"([{"type":"Light","id":"A","pins":[2]}])"));
  ASSERT_CHECK(error, checkDevices(R"([{"type":"Light","id":"A","pins":[2,2]}])"));
  ASSERT_CHECK(error, checkDevices(R"([{"type":"Light","id":"A","pin":2}])"));
  ASSERT_CHECK(error, checkDevices(R"([{"type":"DigitalOut","id":"B","pin":3},{"type":"Light","id":"A","pins":[2,3]}])"));
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_readme_example);
  RUN_TEST(test_system);
  RUN_TEST(test_mqtt);
  RUN_TEST(test_mqtt_discovery);
  RUN_TEST(test_devices);
  RUN_TEST(test_pins);
  return UNITY_END();
}
