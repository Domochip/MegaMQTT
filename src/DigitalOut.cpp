#include "DigitalOut.h"

void DigitalOut::on()
{

    digitalWrite(_pinOut, (_invertOutput ? LOW : HIGH));
    Serial.print(F("[DigitalOut] "));
    Serial.print(_id);
    Serial.println(F(" : ON"));
    publishState("1");
}

void DigitalOut::off()
{
    digitalWrite(_pinOut, (_invertOutput ? HIGH : LOW));
    Serial.print(F("[DigitalOut] "));
    Serial.print(_id);
    Serial.println(F(" : OFF"));
    publishState("0");
}

DigitalOut::DigitalOut(JsonVariant config, EventManager *evtMgr)
{
    if (config["id"].isNull())
        return;

    if (config["pin"].isNull())
        return;

    //call Init
    init(config["id"].as<const char *>(), config["pin"].as<uint8_t>(), config["invert"].as<bool>(), evtMgr);
}

void DigitalOut::init(const char *id, uint8_t pinOut, bool invertOutput, EventManager *evtMgr)
{
    //DEBUG
    Serial.print(F("[DigitalOut] Init("));
    Serial.print(id);
    Serial.print(',');
    Serial.print(pinOut);
    Serial.println(')');

    //check and copy id
    if (!setId(id))
        return;

    //Check if pin is available
    if (!isPinAvailable(pinOut))
        return;

    //save EventManager
    _evtMgr = evtMgr;

    //save pin numbers
    _pinOut = pinOut;

    //save invert output
    _invertOutput = invertOutput;

    //setup output
    pinMode(_pinOut, OUTPUT);
    digitalWrite(_pinOut, (_invertOutput ? HIGH : LOW));

    _initialized = true;

    //Initialization publish
    publishState("0");
}

void DigitalOut::onCommand(const uint8_t *payload, unsigned int length)
{
    if (length != 1)
        return;

    switch (payload[0])
    {
    //0 requested
    case '0':
        off();
        break;
    //1 requested
    case '1':
        on();
        break;
    }
}

void DigitalOut::onPublishRequested()
{
    publishState((digitalRead(_pinOut) == (_invertOutput ? HIGH : LOW)) ? "0" : "1");
}

void DigitalOut::onStatusRequested(JsonObject status)
{
    status[F("type")] = F("DigitalOut");
    status[F("state")] = digitalRead(_pinOut) == (_invertOutput ? HIGH : LOW) ? 0 : 1;
}

const char *DigitalOut::describeEntity(uint8_t index, JsonObject entity, char (&subId)[17])
{
    if (index > 0)
        return NULL;

    entity[F("cmd_t")] = F("~/command");
    entity[F("stat_t")] = F("~/state");
    entity[F("pl_on")] = F("1");
    entity[F("pl_off")] = F("0");
    return PSTR("switch");
}

bool DigitalOut::run()
{
    return false;
}
