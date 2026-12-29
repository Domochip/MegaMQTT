#ifndef TestHelpers_h
#define TestHelpers_h

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string>
#include <vector>
#include <unity.h>

#include "EventManager.h"
#include "HADevice.h"

//Pins stay reserved until the end of the program, so each test must use its own pins

//create a device from its JSON configuration
template <typename T>
T *createDevice(const char *json, EventManager &evtMgr)
{
  DynamicJsonDocument doc(1024);
  TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, json), "invalid JSON in test");
  return new T(doc.as<JsonVariant>(), &evtMgr);
}

//send a MQTT message to a device (topic without baseTopic)
inline bool sendMessage(HADevice &device, const char *topic, const char *payload)
{
  std::string t(topic), p(payload);
  return device.mqttCallback(&t[0], (uint8_t *)&p[0], p.size());
}

//take all waiting events, formatted as "topic=payload topic=payload"
inline std::string takeEvents(EventManager &evtMgr)
{
  std::string result;
  while (EventManager::Event *evt = evtMgr.available())
  {
    if (!result.empty())
      result += ' ';
    result += std::string(evt->topic) + '=' + evt->payload;
    evt->sent = true;
  }
  return result;
}

//let time go, running the device each millisecond
inline void runFor(HADevice &device, uint32_t ms)
{
  while (ms--)
  {
    board.now++;
    device.run();
  }
}

#define ASSERT_EVENTS(expected, evtMgr) TEST_ASSERT_EQUAL_STRING(expected, takeEvents(evtMgr).c_str())

#endif
