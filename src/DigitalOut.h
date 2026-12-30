#ifndef DigitalOut_h
#define DigitalOut_h

#include "HADevice.h"

//MQTT publish :
//  ID/state
//    0,1
//MQTT subscribe :
//  ID/command
//    0,1

class DigitalOut : public HADevice
{
  private:
    uint8_t _pinOut;
    bool _invertOutput = false;

    void on();
    void off();

  protected:
    void onCommand(const uint8_t *payload, unsigned int length) override;
    void onPublishRequested() override;
  void onStatusRequested(JsonObject status) override;

  public:
    DigitalOut(JsonVariant config, EventManager *evtMgr);
    void init(const char *id, uint8_t pinOut, bool invertOutput, EventManager *evtMgr);
    const char *describeEntity(uint8_t index, JsonObject entity, char (&subId)[17]) override;
    bool run() override;
};

#endif
