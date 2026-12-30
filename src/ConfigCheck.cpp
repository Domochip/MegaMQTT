#include "ConfigCheck.h"
#include "HADevice.h"

//text is optional, but if provided it must be a string of maxLength characters max
static bool isTextValid(JsonVariantConst text, size_t maxLength)
{
    return text.isNull() || (text.is<const char *>() && strlen(text.as<const char *>()) <= maxLength);
}

static bool isTextEmpty(JsonVariantConst text)
{
    const char *str = text.as<const char *>();
    return !str || !str[0];
}

static bool isIPv4(const char *str)
{
    for (uint8_t part = 0; part < 4; part++)
    {
        uint16_t value = 0;
        uint8_t digits = 0;
        while (*str >= '0' && *str <= '9' && digits < 3)
        {
            value = value * 10 + (*str++ - '0');
            digits++;
        }
        if (!digits || value > 255 || *str != (part < 3 ? '.' : 0))
            return false;
        str++;
    }
    return true;
}

static bool isOptionalBool(JsonVariantConst value)
{
    return value.isNull() || value.is<bool>();
}

//mark pin as used, return false if pin is not valid or already used
static bool takePin(JsonVariantConst pin, bool *usedPins)
{
    if (!pin.is<long>() || !HADevice::isPinValid(pin.as<long>()) || usedPins[pin.as<long>()])
        return false;
    usedPins[pin.as<long>()] = true;
    return true;
}

bool checkConfig(JsonVariantConst config, char (&error)[CONFIG_ERROR_SIZE])
{
    JsonVariantConst system = config[F("System")];
    JsonVariantConst mqtt = config[F("MQTT")];
    JsonVariantConst devices = config[F("HADevices")];

    const char *problem = NULL; //in PROGMEM

    if (isTextEmpty(system[F("name")]) || !isTextValid(system[F("name")], 16))
        problem = PSTR("System/name must contain 1 to 16 characters");
    else if (!isTextValid(system[F("ip")], 15) || (!isTextEmpty(system[F("ip")]) && !isIPv4(system[F("ip")])))
        problem = PSTR("System/ip is not a valid IP address");
    else if (!isTextValid(system[F("password")], 16))
        problem = PSTR("System/password is limited to 16 characters");
    else if (isTextEmpty(mqtt[F("hostname")]) || !isTextValid(mqtt[F("hostname")], 32))
        problem = PSTR("MQTT/hostname must contain 1 to 32 characters");
    else if (!mqtt[F("port")].isNull() && (!mqtt[F("port")].is<long>() || mqtt[F("port")].as<long>() < 1 || mqtt[F("port")].as<long>() > 65535))
        problem = PSTR("MQTT/port must be between 1 and 65535");
    else if (!isTextValid(mqtt[F("username")], 16))
        problem = PSTR("MQTT/username is limited to 16 characters");
    else if (!isTextValid(mqtt[F("password")], 16))
        problem = PSTR("MQTT/password is limited to 16 characters");
    else if (!isTextValid(mqtt[F("baseTopic")], 16))
        problem = PSTR("MQTT/baseTopic is limited to 16 characters");
    else if (!isOptionalBool(mqtt[F("discovery")]))
        problem = PSTR("MQTT/discovery must be true or false");
    else if (!devices.isNull() && !devices.is<JsonArrayConst>())
        problem = PSTR("HADevices must be a list");
    else if (devices.size() > 48)
        problem = PSTR("Too many HADevices");

    if (problem)
    {
        strlcpy_P(error, problem, sizeof(error));
        return false;
    }

    bool usedPins[54] = {false};

    for (uint8_t i = 0; i < devices.size(); i++)
    {
        JsonVariantConst device = devices[i];
        const char *id = device[F("id")].as<const char *>();
        const char *type = device[F("type")].as<const char *>();
        uint8_t nbPins = 0; //number of values in "pins", 0 for a single "pin"

        if (!HADevice::isIdValid(id))
        {
            snprintf_P(error, sizeof(error), PSTR("HADevice %d : id must contain 1 to 16 characters without / + #"), i + 1);
            return false;
        }

        for (uint8_t j = 0; j < i && !problem; j++)
            if (!strcmp(id, devices[j][F("id")].as<const char *>()))
                problem = PSTR("id already used");

        if (!type)
            problem = PSTR("type is missing");
        else if (!strcmp_P(type, PSTR("Light")) || !strcmp_P(type, PSTR("PilotWire")))
            nbPins = 2;
        else if (!strcmp_P(type, PSTR("RollerShutter")))
        {
            nbPins = 4;
            JsonVariantConst travelTime = device[F("travelTime")];
            if (!travelTime.is<long>() || travelTime.as<long>() < 1 || travelTime.as<long>() > 255)
                problem = PSTR("travelTime must be between 1 and 255");
        }
        else if (strcmp_P(type, PSTR("DigitalOut")) && strcmp_P(type, PSTR("DS18B20Bus")))
            problem = PSTR("unknown type");

        if (!problem && (!isOptionalBool(device[F("invert")]) || !isOptionalBool(device[F("velux")]) || !isOptionalBool(device[F("pushbutton")])))
            problem = PSTR("invert, velux and pushbutton must be true or false");

        if (!problem)
        {
            bool pinsOK = true;
            if (!nbPins)
                pinsOK = takePin(device[F("pin")], usedPins);
            else
            {
                pinsOK = device[F("pins")].size() == nbPins;
                for (uint8_t j = 0; j < nbPins && pinsOK; j++)
                    pinsOK = takePin(device[F("pins")][j], usedPins);
            }
            if (!pinsOK)
                problem = PSTR("pins missing, not usable or already used");
        }

        if (problem)
        {
            snprintf_P(error, sizeof(error), PSTR("HADevice %s : "), id);
            size_t length = strlen(error);
            strlcpy_P(error + length, problem, sizeof(error) - length);
            return false;
        }
    }

    return true;
}
