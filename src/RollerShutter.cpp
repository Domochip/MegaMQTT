#include "RollerShutter.h"

void RollerShutter::goDown()
{
    if (!_initialized)
        return;

    _isMoving = Down;

    if (!_veluxType) //if normal Roller Shutter
    {
        digitalWrite(_pinRollerDir, (_invertOutput ? HIGH : LOW));
        _movementStart = millis();
        digitalWrite(_pinRollerPower, (_invertOutput ? LOW : HIGH));
    }
    else //if Velux Roller Shutter : RollerDir=RollerUp; RollerPower=RollerDown
    {
        digitalWrite(_pinRollerDir, (_invertOutput ? HIGH : LOW));
        _movementStart = millis();
        digitalWrite(_pinRollerPower, (_invertOutput ? LOW : HIGH));
    }
}

void RollerShutter::goUp()
{
    if (!_initialized)
        return;

    _isMoving = Up;

    if (!_veluxType) //if normal Roller Shutter
    {
        digitalWrite(_pinRollerDir, (_invertOutput ? LOW : HIGH));
        _movementStart = millis();
        digitalWrite(_pinRollerPower, (_invertOutput ? LOW : HIGH));
    }
    else //if Velux Roller Shutter : RollerDir=RollerUp; RollerPower=RollerDown
    {
        digitalWrite(_pinRollerPower, (_invertOutput ? HIGH : LOW));
        _movementStart = millis();
        digitalWrite(_pinRollerDir, (_invertOutput ? LOW : HIGH));
    }
}

void RollerShutter::stop()
{
    if (!_initialized)
        return;

    //forget movement waiting for its start
    _nextMovement = No;

    if (_isMoving == No)
        return;

    _outputTimer.stop();

    //Stop movement
    if (!_veluxType) //if normal Roller Shutter
        digitalWrite(_pinRollerPower, (_invertOutput ? HIGH : LOW));
    else //if Velux Roller Shutter : RollerDir=RollerUp; RollerPower=RollerDown
    {
        digitalWrite(_pinRollerPower, (_invertOutput ? HIGH : LOW));
        digitalWrite(_pinRollerDir, (_invertOutput ? HIGH : LOW));
    }

    _currentPosition = getPosition();

    _lastMovement = _isMoving;
    _lastMovementEnd = millis();
    _isMoving = No;

    Serial.print(F("[RollerShutter] "));
    Serial.print(_id);
    Serial.print(F(" is now at "));
    Serial.print(round(_currentPosition));
    Serial.println('%');

    //Send new position through MQTT
    publishState(String(round(_currentPosition)).c_str());
}

float RollerShutter::getPosition()
{
    float position = _currentPosition;
    if (_isMoving != No)
    {
        float distance = ((float)(millis() - _movementStart)) / _travelTime / 10;
        position += _isMoving == Up ? distance : -distance;
    }

    if (position < 0.0)
        return 0.0;
    if (position > 100.0)
        return 100.0;
    return position;
}

bool RollerShutter::isReversePauseOver()
{
    return (uint32_t)(millis() - _lastMovementEnd) >= REVERSE_PAUSE;
}

//start a movement, or plan it if the motor just stopped in the opposite direction
void RollerShutter::start(Movement movement, uint32_t duration)
{
    if (_lastMovement != No && _lastMovement != movement && !isReversePauseOver())
    {
        _nextMovement = movement;
        _nextDuration = duration;
        return;
    }

    _nextMovement = No;
    if (movement == Up)
        goUp();
    else
        goDown();
    _outputTimer.setOnceTimeout(duration);
}

void RollerShutter::goToPosition(uint8_t position)
{
    //if roller is moving, then stop it (and then current Position will be refreshed)
    stop();

    float distance = position - _currentPosition;

    //already there
    if (distance > -0.5 && distance < 0.5)
    {
        publishState(String(round(_currentPosition)).c_str());
        return;
    }

    //go to the right direction for the right duration
    if (distance > 0)
        start(Up, 10.0 * _travelTime * distance);
    else
        start(Down, -10.0 * _travelTime * distance);

    Serial.print(F("[RollerShutter] "));
    Serial.print(_id);
    Serial.print(F(" is going to "));
    Serial.print(position);
    Serial.println('%');
}

RollerShutter::RollerShutter(JsonVariant config, EventManager *evtMgr)
{
    if (config["id"].isNull())
        return;

    if (config["pins"].isNull())
        return;

    if (config["travelTime"].isNull() || config["travelTime"].as<uint8_t>() == 0)
        return;

    if (config["pins"][0].isNull() || config["pins"][1].isNull() || config["pins"][2].isNull() || config["pins"][3].isNull())
        return;

    if (!config["pins"][0].as<uint8_t>() || !config["pins"][1].as<uint8_t>() || !config["pins"][2].as<uint8_t>() || !config["pins"][3].as<uint8_t>())
        return;

    //call Init with parsed values
    init(config["id"].as<const char *>(), config["pins"][0].as<uint8_t>(), config["pins"][1].as<uint8_t>(), config["pins"][2].as<uint8_t>(), config["pins"][3].as<uint8_t>(), config["travelTime"].as<uint8_t>(), config["invert"].as<bool>(), config["velux"].as<bool>(), evtMgr);
}

void RollerShutter::init(const char *id, uint8_t pinBtnUp, uint8_t pinBtnDown, uint8_t pinRollerDir, uint8_t pinRollerPower, uint8_t travelTime, bool invertOutput, bool veluxType, EventManager *evtMgr)
{
    //DEBUG
    Serial.print(F("[RollerShutter] Init("));
    Serial.print(id);
    Serial.print(',');
    Serial.print(pinBtnUp);
    Serial.print(',');
    Serial.print(pinBtnDown);
    Serial.print(',');
    Serial.print(pinRollerDir);
    Serial.print(',');
    Serial.print(pinRollerPower);
    Serial.print(',');
    Serial.print(travelTime);
    Serial.print(',');
    if (!veluxType)
        Serial.print(F("normal"));
    else
        Serial.print(F("velux"));
    Serial.println(F(") -> Closing Shutter to get it ready for operation"));

    //check and copy id
    if (!setId(id))
        return;

    //Check if pins are available
    if (!isPinAvailable(pinBtnUp))
        return;
    if (!isPinAvailable(pinBtnDown))
        return;
    if (!isPinAvailable(pinRollerDir))
        return;
    if (!isPinAvailable(pinRollerPower))
        return;

    //save EventManager
    _evtMgr = evtMgr;

    //start buttons
    _btnUp.attach(pinBtnUp, INPUT_PULLUP);
    _btnUp.interval(DEBOUNCE_INTERVAL);
    _btnDown.attach(pinBtnDown, INPUT_PULLUP);
    _btnDown.interval(DEBOUNCE_INTERVAL);

    //save pin numbers
    _pinRollerDir = pinRollerDir;
    _pinRollerPower = pinRollerPower;

    //save invert output
    _invertOutput = invertOutput;

    //save veluxType
    _veluxType = veluxType;

    //setup outputs, relays off (level is set first, otherwise inverted relays would be on for a moment)
    digitalWrite(_pinRollerDir, (_invertOutput ? HIGH : LOW));
    digitalWrite(_pinRollerPower, (_invertOutput ? HIGH : LOW));
    pinMode(_pinRollerDir, OUTPUT);
    pinMode(_pinRollerPower, OUTPUT);

    //save travel time
    _travelTime = travelTime;

    _initialized = true;

    //Close completely the Roller to initialize position
    //Go Down during full travelTime, then we are Ready
    //Shutter may have been going up just before the restart, so do the pause needed to reverse the movement
    _lastMovement = Up;
    _lastMovementEnd = millis();
    start(Down, 1000UL * _travelTime);
}

void RollerShutter::onCommand(const uint8_t *payload, unsigned int length)
{
    //Stop requested
    if (length == 1 && (payload[0] == 's' || payload[0] == 'S'))
    {
        _positionRequested = false;
        if (_ready) //closing done at startup must be complete to know the position
            stop();
        return;
    }

    uint16_t requestedPosition;
    if (!parseNumber(payload, length, 3, requestedPosition))
        return;

    //fix too wide value
    if (requestedPosition > 100)
        requestedPosition = 100;

    //if shutter is not ready, position will be reached as soon as it is
    if (!_ready)
    {
        _positionRequested = true;
        _requestedPosition = requestedPosition;
        return;
    }

    goToPosition(requestedPosition);
}

void RollerShutter::runButton(Bounce &btn, Movement movement)
{
    if (!btn.update())
        return;

    //button just pressed
    if (btn.fell())
    {
        //no movement is in progress or planned
        if (_isMoving == No && _nextMovement == No)
            //Start full travel time movement (even if we already are at 70%) //TODO maybe improved at a later time
            start(movement, 1000UL * _travelTime);
        else
            stop();
    }

    //button just released AND press where longer than threshold
    if (btn.rose() && btn.previousDuration() > LONGPRESS_THRESHOLD)
        stop();
}

void RollerShutter::onPublishRequested()
{
    //otherwise position will be published at the end of the movement
    if (_ready && _isMoving == No)
        publishState(String(round(_currentPosition)).c_str());
}

void RollerShutter::onStatusRequested(JsonObject status)
{
    status[F("type")] = F("RollerShutter");
    status[F("ready")] = _ready;
    if (_ready) //position is unknown before
        status[F("state")] = round(getPosition());
    if (_isMoving != No)
        status[F("moving")] = _isMoving == Up ? F("up") : F("down");
}

const char *RollerShutter::describeEntity(uint8_t index, JsonObject entity, char (&subId)[17])
{
    if (index > 0)
        return NULL;

    entity[F("dev_cla")] = F("shutter");
    entity[F("cmd_t")] = F("~/command");
    entity[F("pl_open")] = F("100");
    entity[F("pl_cls")] = F("0");
    entity[F("pl_stop")] = F("s");
    entity[F("pos_t")] = F("~/state");
    entity[F("set_pos_t")] = F("~/command");
    return PSTR("cover");
}

bool RollerShutter::run()
{
    if (!_initialized)
        return false;

    //if timer is over then Stop
    if (_outputTimer.isTimeoutOver())
    {
        stop();

        if (!_ready)
        {
            _ready = true;
            Serial.print(F("[RollerShutter] "));
            Serial.print(_id);
            Serial.println(F(" is ready"));

            if (_positionRequested)
                goToPosition(_requestedPosition);
        }
    }

    if (_ready)
    {
        runButton(_btnUp, Up);
        runButton(_btnDown, Down);
    }

    //start planned movement
    if (_nextMovement != No && isReversePauseOver())
        start(_nextMovement, _nextDuration);

    //While RollerShutter going to be ready, we don't need TimeCritical Operation
    if (!_ready)
        return false;

    //if roller is moving (or is going to), we need to watch closely for buttons and timer end
    return _isMoving != No || _nextMovement != No;
}
