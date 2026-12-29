#include "HADevice.h"
#include "MqttTopic.h"

bool HADevice::_usedPins[54] = {false};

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

void HADevice::publishState(const char *value)
{
    char topic[sizeof(_id) + 6]; // /state
    snprintf_P(topic, sizeof(topic), PSTR("%s/state"), _id);
    _evtMgr->addEvent(topic, value);
}

bool HADevice::parseNumber(const uint8_t *payload, unsigned int length, uint8_t maxDigits, uint16_t &value)
{
    if (length == 0 || length > maxDigits)
        return false;

    uint16_t result = 0;
    for (unsigned int i = 0; i < length; i++)
    {
        if (payload[i] < '0' || payload[i] > '9')
            return false;
        result = result * 10 + (payload[i] - '0');
    }

    value = result;
    return true;
}

void HADevice::mqttSubscribe(PubSubClient &mqttClient, const char *baseTopic)
{
    if (!_initialized || !hasCommand())
        return;

    char topic[sizeof(_id) + 8]; // /command
    snprintf_P(topic, sizeof(topic), PSTR("%s/command"), _id);

    char completeTopic[64];
    if (mqttBuildTopic(completeTopic, sizeof(completeTopic), baseTopic, topic))
        mqttClient.subscribe(completeTopic);
}

bool HADevice::mqttCallback(const char *relevantPartOfTopic, const uint8_t *payload, unsigned int length)
{
    if (!_initialized || !hasCommand())
        return false;

    //if relevantPartOfTopic doesn't start with "ID/" then this message is for another device
    size_t idLength = strlen(_id);
    if (strncmp(relevantPartOfTopic, _id, idLength) || relevantPartOfTopic[idLength] != '/')
        return false;

    if (!strcmp_P(relevantPartOfTopic + idLength, PSTR("/command")))
        onCommand(payload, length);

    return true;
}
