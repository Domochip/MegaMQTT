#include "HADevice.h"

bool HADevice::_usedPins[54] = {false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false};

//function used to check if a pin is available and mark it used for other checks
bool HADevice::isPinAvailable(uint8_t pinNumber)
{
    if (pinNumber > 53)
    {
        Serial.print(F("[HADevice][ERROR]Incorrect pin number : "));
        Serial.println(pinNumber);
        return false;
    }
    if (!_usedPins[pinNumber])
    {
        _usedPins[pinNumber] = true;
        return true;
    }
    else
    {
        Serial.print(F("[HADevice][ERROR]Pin number already used : "));
        Serial.println(pinNumber);
    }

    return false;
}

//check id then copy it (id must contain 1 to 16 characters)
bool HADevice::setId(const char *id)
{
    if (!id || !id[0] || strlen(id) >= sizeof(_id))
    {
        Serial.println(F("[HADevice][ERROR]id must contain 1 to 16 characters"));
        return false;
    }

    strcpy(_id, id);
    return true;
}
