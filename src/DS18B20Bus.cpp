#include "DS18B20Bus.h"

//-----------------------------------------------------------------------
// DS18X20 Read ScratchPad command
boolean DS18B20Bus::readScratchPad(byte addr[], byte data[])
{

    boolean crcScratchPadOK = false;

    //read scratchpad (if 3 failures occurs, then return the error
    for (byte i = 0; i < 3; i++)
    {
        // read scratchpad of the current device
        _oneWire.reset();
        _oneWire.select(addr);
        _oneWire.write(0xBE); // Read ScratchPad
        for (byte j = 0; j < 9; j++)
        { // read 9 bytes
            data[j] = _oneWire.read();
        }
        if (_oneWire.crc8(data, 8) == data[8])
        {
            crcScratchPadOK = true;
            i = 3; //end for loop
        }
    }

    return crcScratchPadOK;
}
//------------------------------------------
// DS18X20 Write ScratchPad command
void DS18B20Bus::writeScratchPad(byte addr[], byte th, byte tl, byte cfg)
{

    _oneWire.reset();
    _oneWire.select(addr);
    _oneWire.write(0x4E); // Write ScratchPad
    _oneWire.write(th);   //Th 80°C
    _oneWire.write(tl);   //Tl 0°C
    _oneWire.write(cfg);  //Config
}
//------------------------------------------
// DS18X20 Copy ScratchPad command
void DS18B20Bus::copyScratchPad(byte addr[])
{

    _oneWire.reset();
    _oneWire.select(addr);
    _oneWire.write(0x48); //Copy ScratchPad
}
//------------------------------------------
// Function to initialize DS18X20 sensors
void DS18B20Bus::setupTempSensors()
{
    byte addr[8];
    byte data[9];
    boolean scratchPadReaded;

    //while we find some devices
    while (_oneWire.search(addr))
    {
        //if ROM received is incorrect or not a DS1822 or DS18B20 THEN continue to next device
        if ((_oneWire.crc8(addr, 7) != addr[7]) || (addr[0] != 0x22 && addr[0] != 0x28))
            continue;

        scratchPadReaded = readScratchPad(addr, data);
        //if scratchPad read failed then continue to next 1-Wire device
        if (!scratchPadReaded)
            continue;

        //if config is not correct
        if (data[2] != 0x50 || data[3] != 0x00 || data[4] != 0x7F)
        {

            //write ScratchPad with Th=80°C, Tl=0°C, Config 12bits resolution
            writeScratchPad(addr, 0x50, 0x00, 0x7F);

            scratchPadReaded = readScratchPad(addr, data);
            //if scratchPad read failed then continue to next 1-Wire device
            if (!scratchPadReaded)
                continue;

            //so we finally can copy scratchpad to memory
            copyScratchPad(addr);
        }
    }
}
//------------------------------------------
// DS18X20 Start Temperature conversion
void DS18B20Bus::startConvertT()
{
    _oneWire.reset();
    _oneWire.skip();
    _oneWire.write(0x44); // start conversion
}
//------------------------------------------
// Find next temperature sensor on the bus, return false if there is no more
bool DS18B20Bus::searchTempSensor(byte addr[])
{
    while (_oneWire.search(addr))
        //if ROM received is correct and is a Temperature sensor
        if (_oneWire.crc8(addr, 7) == addr[7] && (addr[0] == 0x10 || addr[0] == 0x22 || addr[0] == 0x28))
            return true;

    return false;
}
//------------------------------------------
// DS18X20 Read and Publish Temperatures from all sensors
void DS18B20Bus::readAndPublishTemperatures()
{
    uint8_t nbROMCode = 0;
    byte(*romCodes)[8] = NULL;

    uint8_t romCode[8];

    //list all romCodes
    _oneWire.reset_search();
    while (searchTempSensor(romCode))
    {
        //allocate memory
        if (!romCodes)
            romCodes = (byte(*)[8])malloc(++nbROMCode * 8 * sizeof(byte));
        else
        {
            //make reallocation
            byte(*newRomCodes)[8] = (byte(*)[8])realloc(romCodes, ++nbROMCode * 8 * sizeof(byte));
            //if reallocation is successfull
            if (newRomCodes != NULL)
                romCodes = newRomCodes; //update romCodes pointer
            else
            {
                //otherwise reallocation failed
                free(romCodes); //free
                return;         //and return
            }
        }

        //copy the romCode
        for (byte i = 0; i < 8; i++)
        {
            romCodes[nbROMCode - 1][i] = romCode[i];
        }
    }

    byte data[12]; //buffer that receive scratchpad
    char topic[sizeof(EventManager::Event::topic)];
    //now read all temperatures
    for (byte i = 0; i < nbROMCode; i++)
    {
        //if read of scratchpad (3 try inside function)
        if (readScratchPad(romCodes[i], data))
        {
            // Convert the data to actual temperature
            // because the result is a 16 bit signed integer, it should
            // be stored to an "int16_t" type, which is always 16 bits
            // even when compiled on a 32 bit processor.
            int16_t raw = (data[1] << 8) | data[0];
            if (romCodes[i][0] == 0x10)
            {                   //type S temp Sensor
                raw = raw << 3; // 9 bit resolution default
                if (data[7] == 0x10)
                {
                    // "count remain" gives full 12 bit resolution
                    raw = (raw & 0xFFF0) + 12 - data[6];
                }
            }
            else
            {
                byte cfg = (data[4] & 0x60);
                // at lower res, the low bits are undefined, so let's zero them
                if (cfg == 0x00)
                    raw = raw & ~7; // 9 bit resolution, 93.75 ms
                else if (cfg == 0x20)
                    raw = raw & ~3; // 10 bit res, 187.5 ms
                else if (cfg == 0x40)
                    raw = raw & ~1; // 11 bit res, 375 ms
                                    // default is 12 bit resolution, 750 ms conversion time
            }

            //Send temperature through MQTT (final temperature is raw/16)
            byte *rom = romCodes[i];
            snprintf_P(topic, sizeof(topic), PSTR("%s/temperatures/%02x%02x%02x%02x%02x%02x%02x%02x/temperature"), _id, rom[0], rom[1], rom[2], rom[3], rom[4], rom[5], rom[6], rom[7]);
            _evtMgr->addEvent(topic, String((float)raw / 16.0, 2).c_str());
        }
    }

    //now we need to free memory of romCodes

    if (romCodes)
        free(romCodes);
}

DS18B20Bus::DS18B20Bus(JsonVariant config, EventManager *evtMgr) : _oneWire(-1)
{
    if (config["id"].isNull())
        return;

    if (config["pin"].isNull())
        return;

    //call Init
    init(config["id"].as<const char *>(), config["pin"].as<uint8_t>(), evtMgr);
}

void DS18B20Bus::init(const char *id, uint8_t pinOneWire, EventManager *evtMgr)
{
    //DEBUG
    Serial.print(F("[DS18B20Bus] Init("));
    Serial.print(id);
    Serial.print(',');
    Serial.print(pinOneWire);
    Serial.println(')');

    //check and copy id
    if (!setId(id))
        return;

    //Check if pin is available
    if (!isPinAvailable(pinOneWire))
        return;

    //save EventManager
    _evtMgr = evtMgr;

    //Configure OneWire
    _oneWire.begin(pinOneWire);

    //Initialize temperature sensors
    setupTempSensors();

    _initialized = true;

    //start convert of temperature
    startConvertT();
    _timer.setOnceTimeout(800);
}

const char *DS18B20Bus::describeEntity(uint8_t index, JsonObject entity, char (&subId)[17])
{
    //each sensor is an entity
    byte rom[8];
    _oneWire.reset_search();
    do
    {
        if (!searchTempSensor(rom))
            return NULL;
    } while (index--);

    snprintf_P(subId, sizeof(subId), PSTR("%02x%02x%02x%02x%02x%02x%02x%02x"), rom[0], rom[1], rom[2], rom[3], rom[4], rom[5], rom[6], rom[7]);

    char topic[2 + 13 + 16 + 12 + 1]; //~/temperatures/+ROMCode(16)+/temperature
    snprintf_P(topic, sizeof(topic), PSTR("~/temperatures/%s/temperature"), subId);
    entity[F("stat_t")] = topic;
    entity[F("dev_cla")] = F("temperature");
    entity[F("stat_cla")] = F("measurement");
    entity[F("unit_of_meas")] = F("°C");
    entity[F("exp_aft")] = PUBLISH_PERIOD * 3; //sensor is unavailable if it doesn't answer anymore
    return PSTR("sensor");
}

bool DS18B20Bus::run()
{
    if (_timer.isTimeoutOver())
    {
        Serial.print(F("[DS18B20Bus] "));
        Serial.print(_id);
        if (_convertInProgress)
        {
            Serial.println(F(" is publishing"));
            _convertInProgress = false;
            readAndPublishTemperatures();
            _timer.setOnceTimeout(PUBLISH_PERIOD * 1000UL - 800);
        }
        else
        {
            Serial.println(F(" is converting"));
            _convertInProgress = true;
            startConvertT();
            _timer.setOnceTimeout(800);
        }
    }
    return false;
}
