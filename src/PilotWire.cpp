#include "PilotWire.h"

void PilotWire::setOrder(uint8_t order)
{
    _currentOrder = order;
    if (_currentOrder <= 10) //0-10 : Arrêt
    {
        //Positive half only
        digitalWrite(_pinPos, (_invertOutput ? LOW : HIGH));
        digitalWrite(_pinNeg, (_invertOutput ? HIGH : LOW));
    }
    else if (_currentOrder <= 20) //11-20 : Hors Gel
    {
        //Negative half only
        digitalWrite(_pinPos, (_invertOutput ? HIGH : LOW));
        digitalWrite(_pinNeg, (_invertOutput ? LOW : HIGH));
    }
    else if (_currentOrder <= 50) //21-30(31-40;41-50) : Eco (Confort-2; Confort-1)
    {
        //Full wave
        digitalWrite(_pinPos, (_invertOutput ? LOW : HIGH));
        digitalWrite(_pinNeg, (_invertOutput ? LOW : HIGH));
    }
    else //51-99 : Confort
    {
        //Nothing on PilotWire
        digitalWrite(_pinPos, (_invertOutput ? HIGH : LOW));
        digitalWrite(_pinNeg, (_invertOutput ? HIGH : LOW));
    }

    Serial.print(F("[PilotWire] "));
    Serial.print(_id);
    Serial.print(F(" received new order : "));
    Serial.println(_currentOrder);

    //Publish new Order back
    publishState(String(_currentOrder).c_str());
}

PilotWire::PilotWire(JsonVariant config, EventManager *evtMgr)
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
    init(config["id"].as<const char *>(), config["pins"][0].as<uint8_t>(), config["pins"][1].as<uint8_t>(), config["invert"].as<bool>(), evtMgr);
}

void PilotWire::init(const char *id, uint8_t pinPos, uint8_t pinNeg, bool invertOutput, EventManager *evtMgr)
{
    Serial.print(F("[PilotWire] Init("));
    Serial.print(id);
    Serial.print(',');
    Serial.print(pinPos);
    Serial.print(',');
    Serial.print(pinNeg);
    Serial.println(')');

    //check and copy id
    if (!setId(id))
        return;

    //Check if pins are available
    if (!isPinAvailable(pinPos))
        return;
    if (!isPinAvailable(pinNeg))
        return;

    //save pointer to Eventmanager
    _evtMgr = evtMgr;

    //save pin numbers
    _pinPos = pinPos;
    _pinNeg = pinNeg;

    //save invert output
    _invertOutput = invertOutput;

    //setup output
    pinMode(_pinPos, OUTPUT);
    digitalWrite(_pinPos, (_invertOutput ? HIGH : LOW));
    pinMode(_pinNeg, OUTPUT);
    digitalWrite(_pinNeg, (_invertOutput ? HIGH : LOW));

    _initialized = true;

    //Initialization publish
    publishState("51");
}

void PilotWire::onCommand(const uint8_t *payload, unsigned int length)
{
    uint16_t newOrder;
    if (parseNumber(payload, length, 2, newOrder))
        setOrder(newOrder);
}

void PilotWire::onPublishRequested()
{
    publishState(String(_currentOrder).c_str());
}

void PilotWire::onStatusRequested(JsonObject status)
{
    status[F("type")] = F("PilotWire");
    status[F("state")] = _currentOrder;
}

const char *PilotWire::describeEntity(uint8_t index, JsonObject entity, char (&subId)[17])
{
    if (index > 0)
        return NULL;

    entity[F("cmd_t")] = F("~/command");
    entity[F("stat_t")] = F("~/state");
    JsonArray options = entity.createNestedArray(F("ops"));
    options.add(F("Arrêt"));
    options.add(F("Hors gel"));
    options.add(F("Eco"));
    options.add(F("Confort"));
    //conversions between orders and options
    entity[F("val_tpl")] = F("{% set v=value|int %}{{'Arrêt' if v<=10 else 'Hors gel' if v<=20 else 'Eco' if v<=50 else 'Confort'}}");
    entity[F("cmd_tpl")] = F("{{{'Arrêt':0,'Hors gel':20,'Eco':50,'Confort':99}[value]}}");
    return PSTR("select");
}

bool PilotWire::run()
{
    return false;
}
