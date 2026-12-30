#include <unity.h>
#include "TestHelpers.h"
#include "DS18B20Bus.h"

EventManager evtMgr;

void setUp()
{
  board.now = 1000;
  takeEvents(evtMgr);
  OneWire::sensors.clear();
}
void tearDown() {}

//raw is the temperature in 1/16 °C
void addSensor(uint8_t serial, int16_t raw, bool corrupted = false)
{
  MockSensor s = {{0x28, serial, 0, 0, 0, 0, 0, 0}, {(uint8_t)raw, (uint8_t)(raw >> 8), 0x50, 0x00, 0x7F, 0xFF, 0, 0x10, 0}, corrupted};
  s.rom[7] = OneWire::crc8(s.rom, 7);
  s.scratchPad[8] = OneWire::crc8(s.scratchPad, 8);
  OneWire::sensors.push_back(s);
}

std::string topicOf(const char *id, size_t sensor)
{
  char crc[3];
  snprintf(crc, sizeof(crc), "%02x", OneWire::sensors[sensor].rom[7]);
  char serial[3];
  snprintf(serial, sizeof(serial), "%02x", OneWire::sensors[sensor].rom[1]);
  return std::string(id) + "/temperatures/28" + serial + "0000000000" + crc + "/temperature";
}

void test_publish_temperatures()
{
  addSensor(1, 20 * 16 + 4);
  addSensor(2, -(10 * 16 + 4));
  HADevice &bus = *createDevice<DS18B20Bus>("{\"id\":\"ABCDEFGHIJKLMNOP\",\"pin\":2}", evtMgr);
  std::string expected = topicOf("ABCDEFGHIJKLMNOP", 0) + "=20.25 " + topicOf("ABCDEFGHIJKLMNOP", 1) + "=-10.25";
  runFor(bus, 2000);
  ASSERT_EVENTS(expected.c_str(), evtMgr);
  runFor(bus, 58000);
  ASSERT_EVENTS("", evtMgr);
  runFor(bus, 2000); //published again each minute
  ASSERT_EVENTS(expected.c_str(), evtMgr);
}

void test_corrupted_sensor_is_ignored()
{
  addSensor(1, 320, true);
  addSensor(2, 320);
  HADevice &bus = *createDevice<DS18B20Bus>("{\"id\":\"T1\",\"pin\":3}", evtMgr);
  runFor(bus, 2000);
  ASSERT_EVENTS((topicOf("T1", 1) + "=20.00").c_str(), evtMgr);
}

void test_no_command()
{
  HADevice &bus = *createDevice<DS18B20Bus>("{\"id\":\"T2\",\"pin\":4}", evtMgr);
  PubSubClient client;
  bus.mqttSubscribe(client, "Mega");
  TEST_ASSERT_EQUAL(0, client.subscriptions.size());
  TEST_ASSERT_FALSE(sendMessage(bus, "T2/command", "1"));
}

std::string statusOf(HADevice &device)
{
  DynamicJsonDocument doc(1024);
  device.getStatus(doc.to<JsonObject>());
  std::string json;
  serializeJson(doc, json);
  return json;
}

void test_status()
{
  addSensor(1, 20 * 16 + 4);
  HADevice &bus = *createDevice<DS18B20Bus>("{\"id\":\"T3\",\"pin\":5}", evtMgr);
  TEST_ASSERT_EQUAL_STRING("{\"id\":\"T3\",\"type\":\"DS18B20Bus\",\"temperatures\":{}}", statusOf(bus).c_str());

  runFor(bus, 2000);
  std::string rom1 = topicOf("", 0).substr(14, 16);
  TEST_ASSERT_EQUAL_STRING(("{\"id\":\"T3\",\"type\":\"DS18B20Bus\",\"temperatures\":{\"" + rom1 + "\":20.25}}").c_str(), statusOf(bus).c_str());

  //first sensor doesn't answer correctly anymore, and another one is added
  OneWire::sensors[0].corrupted = true;
  addSensor(2, -8);
  std::string rom2 = topicOf("", 1).substr(14, 16);
  runFor(bus, 60000);
  TEST_ASSERT_EQUAL_STRING(("{\"id\":\"T3\",\"type\":\"DS18B20Bus\",\"temperatures\":{\"" + rom2 + "\":-0.5}}").c_str(), statusOf(bus).c_str());

  //all are removed
  OneWire::sensors.clear();
  runFor(bus, 60000);
  TEST_ASSERT_EQUAL_STRING("{\"id\":\"T3\",\"type\":\"DS18B20Bus\",\"temperatures\":{}}", statusOf(bus).c_str());
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_publish_temperatures);
  RUN_TEST(test_corrupted_sensor_is_ignored);
  RUN_TEST(test_no_command);
  RUN_TEST(test_status);
  return UNITY_END();
}
