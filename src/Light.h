#ifndef Light_h
#define Light_h

#include "HADevice.h"

#include <Bounce2.h>

//MQTT publish :
//  ID/state
//    0,1
//MQTT subscribe :
//  ID/command
//    0,1,t,T

class Light : public HADevice
{
private:
  Bounce _btn;
  uint8_t _pinLight;
  bool _pushButtonMode = false;
  bool _invertOutput = false;

  void on();
  void off();
  void toggle();

protected:
  void onCommand(const uint8_t *payload, unsigned int length) override;
  void onPublishRequested() override;
  void onStatusRequested(JsonObject status) override;

public:
  Light(JsonVariant config, EventManager *evtMgr);
  void init(const char *id, uint8_t pinBtn, uint8_t pinLight, bool pushButtonMode, bool invertOutput, EventManager *evtMgr);
  const char *describeEntity(uint8_t index, JsonObject entity, char (&subId)[17]) override;
  bool run() override;
};

#endif
