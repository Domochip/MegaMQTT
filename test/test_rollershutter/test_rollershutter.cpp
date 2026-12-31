#include <unity.h>
#include "TestHelpers.h"
#include "RollerShutter.h"

EventManager evtMgr;

void setUp()
{
  board.now = 1000;
  takeEvents(evtMgr);
}
void tearDown() {}

void press(HADevice &device, uint8_t pin, uint32_t duration)
{
  board.level[pin] = LOW;
  runFor(device, duration);
  board.level[pin] = HIGH;
  runFor(device, 50);
}

void test_closes_at_startup()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R0\",\"pins\":[2,3,4,5],\"travelTime\":10}", evtMgr);
  //shutter may have been going up before the restart : pause before closing
  TEST_ASSERT_EQUAL(LOW, board.level[5]);
  runFor(rs, 499);
  TEST_ASSERT_EQUAL(LOW, board.level[5]);
  runFor(rs, 1);
  TEST_ASSERT_EQUAL(LOW, board.level[4]);  //down
  TEST_ASSERT_EQUAL(HIGH, board.level[5]); //power
  runFor(rs, 9900);
  TEST_ASSERT_EQUAL(HIGH, board.level[5]);
  runFor(rs, 200);
  TEST_ASSERT_EQUAL(LOW, board.level[5]);
  ASSERT_EVENTS("R0/state=0", evtMgr);
}

void test_position_commands()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R1\",\"pins\":[6,7,8,9],\"travelTime\":10}", evtMgr);
  runFor(rs, 11100);
  takeEvents(evtMgr);

  sendMessage(rs, "R1/command", "50");
  TEST_ASSERT_EQUAL(HIGH, board.level[8]); //up
  TEST_ASSERT_EQUAL(HIGH, board.level[9]);
  TEST_ASSERT_TRUE(rs.run()); //time critical while moving
  runFor(rs, 4900);
  TEST_ASSERT_EQUAL(HIGH, board.level[9]);
  runFor(rs, 200);
  TEST_ASSERT_EQUAL(LOW, board.level[9]);
  TEST_ASSERT_FALSE(rs.run());
  ASSERT_EVENTS("R1/state=50", evtMgr);

  runFor(rs, 600);
  sendMessage(rs, "R1/command", "50"); //already there
  TEST_ASSERT_EQUAL(LOW, board.level[9]);
  ASSERT_EVENTS("R1/state=50", evtMgr);

  sendMessage(rs, "R1/command", "20");
  TEST_ASSERT_EQUAL(LOW, board.level[8]); //down
  runFor(rs, 3100);
  ASSERT_EVENTS("R1/state=20", evtMgr);

  runFor(rs, 600);
  sendMessage(rs, "R1/command", "999"); //limited to 100
  runFor(rs, 8100);
  ASSERT_EVENTS("R1/state=100", evtMgr);

  sendMessage(rs, "R1/command", "5x");
  sendMessage(rs, "R1/command", "0000");
  sendMessage(rs, "R1/command", "");
  TEST_ASSERT_EQUAL(LOW, board.level[9]);
  ASSERT_EVENTS("", evtMgr);
}

void test_long_travel_time()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R2\",\"pins\":[22,23,24,25],\"travelTime\":120}", evtMgr);
  runFor(rs, 500);
  runFor(rs, 119900);
  TEST_ASSERT_EQUAL(HIGH, board.level[25]);
  runFor(rs, 200);
  TEST_ASSERT_EQUAL(LOW, board.level[25]);
  takeEvents(evtMgr);
  runFor(rs, 600);
  sendMessage(rs, "R2/command", "100");
  runFor(rs, 119900);
  TEST_ASSERT_EQUAL(HIGH, board.level[25]);
  runFor(rs, 200);
  ASSERT_EVENTS("R2/state=100", evtMgr);
}

void test_buttons()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R3\",\"pins\":[14,15,16,17],\"travelTime\":10}", evtMgr);
  runFor(rs, 11100);
  takeEvents(evtMgr);

  press(rs, 14, 200); //short press : complete movement
  TEST_ASSERT_EQUAL(HIGH, board.level[17]);
  runFor(rs, 10000);
  TEST_ASSERT_EQUAL(LOW, board.level[17]);
  ASSERT_EVENTS("R3/state=100", evtMgr);

  runFor(rs, 600);
  press(rs, 15, 200);
  runFor(rs, 2800);
  press(rs, 14, 200); //any button stops a movement
  TEST_ASSERT_EQUAL(LOW, board.level[17]);
  ASSERT_EVENTS("R3/state=70", evtMgr);

  press(rs, 15, 2000); //long press : moves until released
  TEST_ASSERT_EQUAL(LOW, board.level[17]);
  ASSERT_EVENTS("R3/state=50", evtMgr);
}

void test_velux_inverted()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R4\",\"pins\":[18,19,20,21],\"travelTime\":10,\"velux\":true,\"invert\":true}", evtMgr);
  TEST_ASSERT_EQUAL(HIGH, board.level[20]); //both relays off during the pause
  TEST_ASSERT_EQUAL(HIGH, board.level[21]);
  runFor(rs, 500);
  TEST_ASSERT_EQUAL(HIGH, board.level[20]); //up relay off
  TEST_ASSERT_EQUAL(LOW, board.level[21]);  //down relay on
  runFor(rs, 10100);
  TEST_ASSERT_EQUAL(HIGH, board.level[20]);
  TEST_ASSERT_EQUAL(HIGH, board.level[21]);
  sendMessage(rs, "R4/command", "100");
  TEST_ASSERT_EQUAL(HIGH, board.level[20]); //pause before going up
  runFor(rs, 600);
  TEST_ASSERT_EQUAL(LOW, board.level[20]);
  TEST_ASSERT_EQUAL(HIGH, board.level[21]);
}

void test_pause_before_reversing()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R5\",\"pins\":[26,27,28,29],\"travelTime\":10}", evtMgr);
  runFor(rs, 11100);
  sendMessage(rs, "R5/command", "80");
  runFor(rs, 5000);
  takeEvents(evtMgr);

  sendMessage(rs, "R5/command", "20"); //opposite direction
  ASSERT_EVENTS("R5/state=50", evtMgr);
  for (int i = 0; i < 499; i++)
  {
    TEST_ASSERT_TRUE(rs.run());
    TEST_ASSERT_EQUAL(LOW, board.level[29]);
    runFor(rs, 1);
  }
  runFor(rs, 1);
  TEST_ASSERT_EQUAL(HIGH, board.level[29]);
  TEST_ASSERT_EQUAL(LOW, board.level[28]);
  runFor(rs, 3100); //the pause doesn't shorten the movement
  ASSERT_EVENTS("R5/state=20", evtMgr);

  sendMessage(rs, "R5/command", "10"); //same direction : no pause
  TEST_ASSERT_EQUAL(HIGH, board.level[29]);
}

void test_button_cancels_planned_movement()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R6\",\"pins\":[30,31,32,33],\"travelTime\":10}", evtMgr);
  runFor(rs, 11100);
  sendMessage(rs, "R6/command", "80");
  runFor(rs, 5000);
  sendMessage(rs, "R6/command", "20");
  press(rs, 30, 200);
  runFor(rs, 1000);
  TEST_ASSERT_EQUAL(LOW, board.level[33]);
  TEST_ASSERT_FALSE(rs.run());
}

void test_command_during_startup()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R7\",\"pins\":[34,35,36,37],\"travelTime\":10}", evtMgr);
  runFor(rs, 2000);
  sendMessage(rs, "R7/command", "70");
  sendMessage(rs, "R7/command", "30");
  runFor(rs, 8400);
  TEST_ASSERT_EQUAL(HIGH, board.level[37]); //still closing
  TEST_ASSERT_EQUAL(LOW, board.level[36]);
  runFor(rs, 4000);
  ASSERT_EVENTS("R7/state=0 R7/state=30", evtMgr);
}

void test_stop_command()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R8\",\"pins\":[38,39,40,41],\"travelTime\":10}", evtMgr);
  runFor(rs, 1000);
  sendMessage(rs, "R8/command", "50");
  sendMessage(rs, "R8/command", "s"); //cancels 50 but not the closing done at startup
  TEST_ASSERT_EQUAL(HIGH, board.level[41]);
  runFor(rs, 10100);
  TEST_ASSERT_EQUAL(LOW, board.level[41]);
  ASSERT_EVENTS("R8/state=0", evtMgr);

  sendMessage(rs, "R8/command", "100");
  runFor(rs, 3000);
  sendMessage(rs, "R8/command", "S");
  TEST_ASSERT_EQUAL(LOW, board.level[41]);
  ASSERT_EVENTS("R8/state=30", evtMgr);
}

void test_publish_current_state()
{
  HADevice &rs = *createDevice<RollerShutter>("{\"id\":\"R9\",\"pins\":[42,43,44,45],\"travelTime\":10}", evtMgr);
  rs.publishCurrentState(); //position is not known yet
  ASSERT_EVENTS("", evtMgr);
  runFor(rs, 11100);
  takeEvents(evtMgr);
  rs.publishCurrentState();
  ASSERT_EVENTS("R9/state=0", evtMgr);
  sendMessage(rs, "R9/command", "50");
  rs.publishCurrentState(); //moving
  ASSERT_EVENTS("", evtMgr);
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_closes_at_startup);
  RUN_TEST(test_position_commands);
  RUN_TEST(test_long_travel_time);
  RUN_TEST(test_buttons);
  RUN_TEST(test_velux_inverted);
  RUN_TEST(test_pause_before_reversing);
  RUN_TEST(test_button_cancels_planned_movement);
  RUN_TEST(test_command_during_startup);
  RUN_TEST(test_stop_command);
  RUN_TEST(test_publish_current_state);
  return UNITY_END();
}
