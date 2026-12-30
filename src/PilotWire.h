#ifndef PilotWire_h
#define PilotWire_h

#include "HADevice.h"
#include "VerySimpleTimer.h"

/*
  PilotWire Orders :
  - 0-10 : Arrêt
  - 11-20 : Hors Gel
  - 21-30 : Eco
  - 31-40 : Confort-2   //NOT YET AVAILABLE (= Eco)
  - 41-50 : Confort-1   //NOT YET AVAILABLE (= Eco)
  - 51-99 : Confort
*/

//MQTT publish :
//  ID/state
//    0->99
//MQTT subscribe :
//  ID/command
//    0->99

class PilotWire : public HADevice
{
  private:
    uint8_t _currentOrder = 51;
    uint8_t _pinPos, _pinNeg;
    bool _invertOutput = false;

    void setOrder(uint8_t order);

  protected:
    void onCommand(const uint8_t *payload, unsigned int length) override;
    void onPublishRequested() override;
  void onStatusRequested(JsonObject status) override;

  public:
    PilotWire(JsonVariant config, EventManager *evtMgr);
    void init(const char *id, uint8_t pinPos, uint8_t pinNeg, bool invertOutput, EventManager *evtMgr);
    const char *describeEntity(uint8_t index, JsonObject entity, char (&subId)[17]) override;
    bool run() override;
};

#endif
