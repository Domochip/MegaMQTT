#include "Light.h"

void Light::on()
{
    if (digitalRead(_pinLight) == (_invertOutput ? HIGH : LOW))
    {
        digitalWrite(_pinLight, (_invertOutput ? LOW : HIGH));
        publishState("1");
    }
}

void Light::off()
{
    if (digitalRead(_pinLight) == (_invertOutput ? LOW : HIGH))
    {
        digitalWrite(_pinLight, (_invertOutput ? HIGH : LOW));
        publishState("0");
    }
}

void Light::toggle()
{
    digitalWrite(_pinLight, !digitalRead(_pinLight));
    publishState((digitalRead(_pinLight) == (_invertOutput ? HIGH : LOW)) ? "0" : "1");
}

Light::Light(JsonVariant config, EventManager *evtMgr)
{
    if (config["id"].isNull())
        return;

    if (config["pins"].isNull())
        return;

    if (config["pins"][0].isNull() || config["pins"][1].isNull())
        return;

    if (!config["pins"][0].as<uint8_t>() || !config["pins"][1].as<uint8_t>())
        return;

    //call Init with parsed values
    init(config["id"].as<const char *>(), config["pins"][0].as<uint8_t>(), config["pins"][1].as<uint8_t>(), config["pushbutton"].as<bool>(), config["invert"].as<bool>(), evtMgr);
}

void Light::init(const char *id, uint8_t pinBtn, uint8_t pinLight, bool pushButtonMode, bool invertOutput, EventManager *evtMgr)
{
    Serial.print(F("[Light] Init("));
    Serial.print(id);
    Serial.print(',');
    Serial.print(pinBtn);
    Serial.print(',');
    Serial.print(pinLight);
    if (pushButtonMode)
    {
        Serial.print(',');
        Serial.print(F("pushButtonMode"));
    }
    Serial.println(')');

    //check and copy id
    if (!setId(id))
        return;

    //Check if pins are available
    if (!isPinAvailable(pinBtn))
        return;
    if (!isPinAvailable(pinLight))
        return;

    //save pointer to Eventmanager
    _evtMgr = evtMgr;

    //start button
    _btn.attach(pinBtn, INPUT_PULLUP);
    _btn.interval(25);

    //save pin numbers
    _pinLight = pinLight;

    //save invert output
    _invertOutput = invertOutput;

    //setup output
    pinMode(_pinLight, OUTPUT);
    digitalWrite(_pinLight, (_invertOutput ? HIGH : LOW));

    //save pushButtonMode
    _pushButtonMode = pushButtonMode;

    _initialized = true;

    //Initialization publish
    publishState("0");
}

void Light::onCommand(const uint8_t *payload, unsigned int length)
{
    if (length != 1)
        return;

    switch (payload[0])
    {
    //OFF requested
    case '0':
        off();
        break;
    //ON requested
    case '1':
        on();
        break;
    //Toggle requested
    case 't':
    case 'T':
        toggle();
        break;
    }
}

void Light::onPublishRequested()
{
    publishState((digitalRead(_pinLight) == (_invertOutput ? HIGH : LOW)) ? "0" : "1");
}

void Light::onStatusRequested(JsonObject status)
{
    status[F("type")] = F("Light");
    status[F("state")] = digitalRead(_pinLight) == (_invertOutput ? HIGH : LOW) ? 0 : 1;
}

const char *Light::describeEntity(uint8_t index, JsonObject entity, char (&subId)[17])
{
    if (index > 0)
        return NULL;

    entity[F("cmd_t")] = F("~/command");
    entity[F("stat_t")] = F("~/state");
    entity[F("pl_on")] = F("1");
    entity[F("pl_off")] = F("0");
    return PSTR("light");
}

bool Light::run()
{
    if (!_initialized)
        return false;

    //if button state changed AND (not a pushButton OR input rose)
    if (_btn.update() && (!_pushButtonMode || _btn.rose()))
        toggle(); //then invert output

    //no time critical state, so always false is returned
    return false;
}
