#include <unity.h>
#include "TestHelpers.h"
#include "VerySimpleTimer.h"
#include "DigitalOut.h"
#include "MqttTopic.h"

void setUp() { board.now = 1000; }
void tearDown() {}

void test_timer_once()
{
  VerySimpleTimer timer;
  TEST_ASSERT_FALSE(timer.isTimeoutOver());
  timer.setOnceTimeout(70000);
  board.now += 69999;
  TEST_ASSERT_FALSE(timer.isTimeoutOver());
  board.now += 1;
  TEST_ASSERT_TRUE(timer.isTimeoutOver());
  TEST_ASSERT_FALSE(timer.isActive());
  TEST_ASSERT_FALSE(timer.isTimeoutOver());
}

void test_timer_periodic()
{
  VerySimpleTimer timer;
  timer.setTimeout(100);
  for (int i = 0; i < 3; i++)
  {
    board.now += 99;
    TEST_ASSERT_FALSE(timer.isTimeoutOver());
    board.now += 1;
    TEST_ASSERT_TRUE(timer.isTimeoutOver());
  }
  timer.stop();
  board.now += 100;
  TEST_ASSERT_FALSE(timer.isTimeoutOver());
}

void test_timer_millis_rollover()
{
  VerySimpleTimer timer;
  board.now = 0xFFFFFF00;
  timer.setOnceTimeout(1000);
  board.now += 999;
  TEST_ASSERT_FALSE(timer.isTimeoutOver());
  board.now += 1;
  TEST_ASSERT_TRUE(timer.isTimeoutOver());
}

void test_events_order_and_retry()
{
  EventManager evtMgr;
  TEST_ASSERT_NULL(evtMgr.available());
  evtMgr.addEvent("a", "1");
  evtMgr.addEvent("b", "2");
  for (int i = 0; i < MAX_RETRY_NUMBER; i++)
  {
    TEST_ASSERT_EQUAL_STRING("a", evtMgr.available()->topic);
    evtMgr.available()->retryLeft--;
  }
  ASSERT_EVENTS("b=2", evtMgr);
}

void test_events_oldest_are_dropped()
{
  EventManager evtMgr;
  for (int i = 0; i < NUMBER_OF_EVENTS + 1; i++)
    evtMgr.addEvent("n", String(i).c_str());
  TEST_ASSERT_EQUAL_STRING("1", evtMgr.available()->payload);
}

void test_id_length()
{
  EventManager evtMgr;
  createDevice<DigitalOut>("{\"id\":\"ABCDEFGHIJKLMNOP\",\"pin\":40}", evtMgr);
  ASSERT_EVENTS("ABCDEFGHIJKLMNOP/state=0", evtMgr);
  createDevice<DigitalOut>("{\"id\":\"ABCDEFGHIJKLMNOPQ\",\"pin\":41}", evtMgr);
  createDevice<DigitalOut>("{\"id\":\"\",\"pin\":41}", evtMgr);
  createDevice<DigitalOut>("{\"id\":\"a/b\",\"pin\":41}", evtMgr);
  createDevice<DigitalOut>("{\"id\":12,\"pin\":41}", evtMgr);
  createDevice<DigitalOut>("{\"pin\":41}", evtMgr);
  ASSERT_EVENTS("", evtMgr);
}

void test_pins()
{
  EventManager evtMgr;
  createDevice<DigitalOut>("{\"id\":\"A\",\"pin\":49}", evtMgr);
  ASSERT_EVENTS("A/state=0", evtMgr);
  createDevice<DigitalOut>("{\"id\":\"B\",\"pin\":49}", evtMgr); //already used
  createDevice<DigitalOut>("{\"id\":\"C\",\"pin\":54}", evtMgr); //doesn't exist
  createDevice<DigitalOut>("{\"id\":\"D\",\"pin\":50}", evtMgr); //used by Ethernet
  createDevice<DigitalOut>("{\"id\":\"E\",\"pin\":1}", evtMgr);  //used by Serial
  ASSERT_EVENTS("", evtMgr);
}

void assertTopic(const char *expected, const char *baseTopic)
{
  char buffer[32];
  TEST_ASSERT_TRUE(mqttBuildTopic(buffer, sizeof(buffer), baseTopic, "L0/state"));
  TEST_ASSERT_EQUAL_STRING(expected, buffer);
  TEST_ASSERT_EQUAL_STRING("L0/state", mqttRemoveBaseTopic(buffer, baseTopic));
}

void test_topics()
{
  assertTopic("Mega/L0/state", "Mega");
  assertTopic("Mega/L0/state", "Mega/");
  assertTopic("L0/state", "");
  char buffer[13];
  TEST_ASSERT_FALSE(mqttBuildTopic(buffer, sizeof(buffer), "Mega", "L0/state"));
  TEST_ASSERT_NULL(mqttRemoveBaseTopic("Other/L0/state", "Mega"));
  TEST_ASSERT_NULL(mqttRemoveBaseTopic("Mega2/L0/state", "Mega"));
}

void test_rejected_device_ignores_mqtt()
{
  EventManager evtMgr;
  HADevice &device = *createDevice<DigitalOut>("{\"id\":\"Z\",\"pin\":54}", evtMgr);
  PubSubClient client;
  device.mqttSubscribe(client, "Mega");
  TEST_ASSERT_EQUAL(0, client.subscriptions.size());
  TEST_ASSERT_FALSE(sendMessage(device, "Z/command", "1"));
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_timer_once);
  RUN_TEST(test_timer_periodic);
  RUN_TEST(test_timer_millis_rollover);
  RUN_TEST(test_events_order_and_retry);
  RUN_TEST(test_events_oldest_are_dropped);
  RUN_TEST(test_id_length);
  RUN_TEST(test_pins);
  RUN_TEST(test_topics);
  RUN_TEST(test_rejected_device_ignores_mqtt);
  return UNITY_END();
}
