#ifndef RollerShutter_h
#define RollerShutter_h

#include "HADevice.h"

#include <Bounce2.h>
#include "VerySimpleTimer.h"

//MQTT publish :
//  ID/state
//    0->100
//MQTT subscribe :
//  ID/command
//    0->100,s,S

#define DEBOUNCE_INTERVAL 25
#define LONGPRESS_THRESHOLD 1000
#define REVERSE_PAUSE 500 //minimum time (ms) between a movement and the opposite one, to protect the motor

class RollerShutter : public HADevice
{
private:
  enum Movement
  {
    No,
    Down,
    Up
  };

  Bounce _btnUp, _btnDown;
  uint8_t _pinRollerDir, _pinRollerPower; //For Velux Roler Shutter : RollerDir=RollerUp; RollerPower=RollerDown
  uint8_t _travelTime = 0;
  bool _invertOutput = false;
  bool _veluxType = false;
  float _currentPosition = 0.0;

  bool _ready = false;
  unsigned long _movementStart = 0;
  Movement _isMoving = No;
  VerySimpleTimer _outputTimer;

  Movement _lastMovement = No; //last movement done
  uint32_t _lastMovementEnd = 0;
  Movement _nextMovement = No; //movement waiting for the end of REVERSE_PAUSE
  uint32_t _nextDuration = 0;

  bool _positionRequested = false; //position received while the shutter was not ready
  uint8_t _requestedPosition = 0;

  void goDown();
  void goUp();
  void stop();
  float getPosition(); //current position, even during a movement
  bool isReversePauseOver();
  void start(Movement movement, uint32_t duration);
  void goToPosition(uint8_t position);
  void runButton(Bounce &btn, Movement movement);

protected:
  void onCommand(const uint8_t *payload, unsigned int length) override;
  void onPublishRequested() override;
  void onStatusRequested(JsonObject status) override;

public:
  RollerShutter(JsonVariant config, EventManager *evtMgr);
  void init(const char *id, uint8_t pinBtnUp, uint8_t pinBtnDown, uint8_t pinRollerDir, uint8_t pinRollerPower, uint8_t travelTime, bool invertOutput, bool veluxType, EventManager *evtMgr);
  const char *describeEntity(uint8_t index, JsonObject entity, char (&subId)[17]) override;
  bool run() override;
};

#endif
