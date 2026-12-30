#ifndef HADevice_h
#define HADevice_h

#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>

#include "EventManager.h"

class HADevice
{
private:
  static bool _usedPins[54];

protected:
  bool _initialized = false;
  char _id[17] = {0};
  EventManager *_evtMgr = NULL;

  bool isPinAvailable(uint8_t pinNumber);
  bool setId(const char *id);

  //publish value to ID/state
  void publishState(const char *value);

  //convert a payload made of 1 to maxDigits digits, return false if payload is something else
  static bool parseNumber(const uint8_t *payload, unsigned int length, uint8_t maxDigits, uint16_t &value);

  //does this device listen to ID/command
  virtual bool hasCommand() { return true; }
  //called when a message is received on ID/command
  virtual void onCommand(const uint8_t *payload, unsigned int length) {}
  //publish current state again (called after each connection to the broker)
  virtual void onPublishRequested() {}
  //fill type and current state for the web page
  virtual void onStatusRequested(JsonObject status) {}

public:
  //rules used to check configuration
  static bool isIdValid(const char *id);  //1 to 16 characters without / + #
  static bool isPinValid(long pinNumber); //exists and not used by Serial or Ethernet

  void mqttSubscribe(PubSubClient &mqttClient, const char *baseTopic);
  //return true if the message was for this device
  bool mqttCallback(const char *relevantPartOfTopic, const uint8_t *payload, unsigned int length);
  void publishCurrentState();
  //same commands as MQTT, return false if this device doesn't accept commands
  bool executeCommand(const uint8_t *payload, unsigned int length);
  void getStatus(JsonObject status);

  const char *getId() const { return _id; }
  bool isInitialized() { return _initialized; }

  //Home Assistant discovery : describe an entity of this device ("~" is baseTopic/ID in topics)
  // - fill specific fields in entity
  // - fill subId if device owns multiple entities
  // - return Home Assistant component name (in PROGMEM), or NULL if there is no entity for this index
  virtual const char *describeEntity(uint8_t index, JsonObject entity, char (&subId)[17]) { return NULL; }

  //return true if a time critical operation is in progress
  virtual bool run() = 0;
};

#endif
