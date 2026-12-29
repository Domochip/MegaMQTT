#include <unity.h>
#include "TestHelpers.h"
#include "DigitalOut.h"
#include "Light.h"
#include "PilotWire.h"

EventManager evtMgr;

void setUp()
{
  board.now = 1000;
  takeEvents(evtMgr);
}
void tearDown() {}

void test_digitalout()
{
  HADevice &out = *createDevice<DigitalOut>("{\"id\":\"D0\",\"pin\":2}", evtMgr);
  TEST_ASSERT_EQUAL(OUTPUT, board.mode[2]);
  TEST_ASSERT_EQUAL(LOW, board.level[2]);
  ASSERT_EVENTS("D0/state=0", evtMgr);

  TEST_ASSERT_TRUE(sendMessage(out, "D0/command", "1"));
  TEST_ASSERT_EQUAL(HIGH, board.level[2]);
  ASSERT_EVENTS("D0/state=1", evtMgr);

  TEST_ASSERT_TRUE(sendMessage(out, "D0/command", "0"));
  TEST_ASSERT_EQUAL(LOW, board.level[2]);
  ASSERT_EVENTS("D0/state=0", evtMgr);
}

void test_digitalout_inverted()
{
  HADevice &out = *createDevice<DigitalOut>("{\"id\":\"D1\",\"pin\":3,\"invert\":true}", evtMgr);
  TEST_ASSERT_EQUAL(HIGH, board.level[3]);
  sendMessage(out, "D1/command", "1");
  TEST_ASSERT_EQUAL(LOW, board.level[3]);
  ASSERT_EVENTS("D1/state=0 D1/state=1", evtMgr);
}

void test_messages_filtering()
{
  HADevice &out = *createDevice<DigitalOut>("{\"id\":\"D2\",\"pin\":4}", evtMgr);
  takeEvents(evtMgr);
  TEST_ASSERT_FALSE(sendMessage(out, "D21/command", "1")); //other device with same beginning
  TEST_ASSERT_FALSE(sendMessage(out, "X/command", "1"));
  sendMessage(out, "D2/state", "1");
  sendMessage(out, "D2/command", "");
  sendMessage(out, "D2/command", "10");
  sendMessage(out, "D2/command", "x");
  TEST_ASSERT_EQUAL(LOW, board.level[4]);
  ASSERT_EVENTS("", evtMgr);
}

void test_subscription()
{
  HADevice &out = *createDevice<DigitalOut>("{\"id\":\"D3\",\"pin\":5}", evtMgr);
  PubSubClient client;
  out.mqttSubscribe(client, "Mega");
  out.mqttSubscribe(client, "Mega/");
  TEST_ASSERT_EQUAL(2, client.subscriptions.size());
  TEST_ASSERT_EQUAL_STRING("Mega/D3/command", client.subscriptions[0].c_str());
  TEST_ASSERT_EQUAL_STRING("Mega/D3/command", client.subscriptions[1].c_str());
}

void test_light_commands()
{
  HADevice &light = *createDevice<Light>("{\"id\":\"L0\",\"pins\":[6,7]}", evtMgr);
  TEST_ASSERT_EQUAL(INPUT_PULLUP, board.mode[6]);
  ASSERT_EVENTS("L0/state=0", evtMgr);
  sendMessage(light, "L0/command", "1");
  TEST_ASSERT_EQUAL(HIGH, board.level[7]);
  sendMessage(light, "L0/command", "1"); //already on
  sendMessage(light, "L0/command", "t");
  sendMessage(light, "L0/command", "T");
  sendMessage(light, "L0/command", "0");
  TEST_ASSERT_EQUAL(LOW, board.level[7]);
  ASSERT_EVENTS("L0/state=1 L0/state=0 L0/state=1 L0/state=0", evtMgr);
}

void test_light_switch()
{
  HADevice &light = *createDevice<Light>("{\"id\":\"L1\",\"pins\":[8,9],\"invert\":true}", evtMgr);
  takeEvents(evtMgr);
  runFor(light, 100);
  board.level[8] = LOW; //each change toggles the light
  runFor(light, 100);
  TEST_ASSERT_EQUAL(LOW, board.level[9]);
  ASSERT_EVENTS("L1/state=1", evtMgr);
  board.level[8] = HIGH;
  runFor(light, 100);
  ASSERT_EVENTS("L1/state=0", evtMgr);
  board.level[8] = LOW; //bounce shorter than debounce interval
  runFor(light, 10);
  board.level[8] = HIGH;
  runFor(light, 100);
  ASSERT_EVENTS("", evtMgr);
}

void test_light_pushbutton()
{
  HADevice &light = *createDevice<Light>("{\"id\":\"L2\",\"pins\":[22,23],\"pushbutton\":true}", evtMgr);
  takeEvents(evtMgr);
  board.level[22] = LOW;
  runFor(light, 100);
  ASSERT_EVENTS("", evtMgr);
  board.level[22] = HIGH; //only release toggles the light
  runFor(light, 100);
  ASSERT_EVENTS("L2/state=1", evtMgr);
}

void assertPilotWire(HADevice &pw, const char *order, uint8_t pos, uint8_t neg)
{
  sendMessage(pw, "PW0/command", order);
  TEST_ASSERT_EQUAL_MESSAGE(pos, board.level[12], order);
  TEST_ASSERT_EQUAL_MESSAGE(neg, board.level[13], order);
  ASSERT_EVENTS((std::string("PW0/state=") + order).c_str(), evtMgr);
}

void test_pilotwire()
{
  HADevice &pw = *createDevice<PilotWire>("{\"id\":\"PW0\",\"pins\":[12,13]}", evtMgr);
  ASSERT_EVENTS("PW0/state=51", evtMgr);
  assertPilotWire(pw, "0", HIGH, LOW);
  assertPilotWire(pw, "10", HIGH, LOW);
  assertPilotWire(pw, "11", LOW, HIGH);
  assertPilotWire(pw, "20", LOW, HIGH);
  assertPilotWire(pw, "21", HIGH, HIGH);
  assertPilotWire(pw, "50", HIGH, HIGH);
  assertPilotWire(pw, "51", LOW, LOW);
  assertPilotWire(pw, "99", LOW, LOW);
  sendMessage(pw, "PW0/command", "100");
  sendMessage(pw, "PW0/command", "1x");
  sendMessage(pw, "PW0/command", "-1");
  sendMessage(pw, "PW0/command", "");
  ASSERT_EVENTS("", evtMgr);
}

void test_publish_current_state()
{
  HADevice &out = *createDevice<DigitalOut>("{\"id\":\"D4\",\"pin\":24,\"invert\":true}", evtMgr);
  HADevice &light = *createDevice<Light>("{\"id\":\"L3\",\"pins\":[25,26]}", evtMgr);
  HADevice &pw = *createDevice<PilotWire>("{\"id\":\"PW1\",\"pins\":[27,28]}", evtMgr);
  sendMessage(out, "D4/command", "1");
  sendMessage(light, "L3/command", "1");
  sendMessage(pw, "PW1/command", "15");
  takeEvents(evtMgr);
  out.publishCurrentState();
  light.publishCurrentState();
  pw.publishCurrentState();
  ASSERT_EVENTS("D4/state=1 L3/state=1 PW1/state=15", evtMgr);
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_digitalout);
  RUN_TEST(test_digitalout_inverted);
  RUN_TEST(test_messages_filtering);
  RUN_TEST(test_subscription);
  RUN_TEST(test_light_commands);
  RUN_TEST(test_light_switch);
  RUN_TEST(test_light_pushbutton);
  RUN_TEST(test_pilotwire);
  RUN_TEST(test_publish_current_state);
  return UNITY_END();
}
