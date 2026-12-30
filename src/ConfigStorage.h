#ifndef ConfigStorage_h
#define ConfigStorage_h

#include <Arduino.h>
#include <EEPROM.h>

//configuration is stored in EEPROM as a JSON text, with an ending 0 (included in this size)
#define CONFIG_STORAGE_SIZE 1536

//read stored configuration (to give to deserializeJson)
class ConfigReader
{
private:
  uint16_t _position = 0;

public:
  int read()
  {
    if (_position >= CONFIG_STORAGE_SIZE - 1)
      return -1;
    uint8_t c = EEPROM.read(_position);
    if (!c)
      return -1;
    _position++;
    return c;
  }
  size_t readBytes(char *buffer, size_t length)
  {
    size_t count = 0;
    int c;
    while (count < length && (c = read()) >= 0)
      buffer[count++] = c;
    return count;
  }
};

//replace stored configuration (to give to serializeJson, then call end)
//size must be checked before
class ConfigWriter
{
private:
  uint16_t _position = 0;

public:
  size_t write(uint8_t c)
  {
    if (_position >= CONFIG_STORAGE_SIZE)
      return 0;
    EEPROM.update(_position++, c);
    yield(); //writing EEPROM is slow
    return 1;
  }
  size_t write(const uint8_t *data, size_t length)
  {
    size_t count = 0;
    while (count < length && write(data[count]))
      count++;
    return count;
  }
  void end() { write((uint8_t)0); }
};

#endif
