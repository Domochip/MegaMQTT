#include "VerySimpleTimer.h"

void VerySimpleTimer::setOnceTimeout(uint32_t d)
{
    setTimeout(d);
    _once = true;
};
void VerySimpleTimer::setTimeout(uint32_t d)
{
    _once = false;
    _timeoutDuration = d;
    reset();
};
void VerySimpleTimer::reset()
{
    _startMillis = millis();
    _active = true;
};
void VerySimpleTimer::stop()
{
    _active = false;
};
bool VerySimpleTimer::isTimeoutOver()
{
    if (_active && (uint32_t)(millis() - _startMillis) >= _timeoutDuration)
    {
        if (_once)
            _active = false;
        else
            _startMillis += _timeoutDuration;

        return true;
    }
    return false;
};

bool VerySimpleTimer::isActive()
{
    return _active;
};