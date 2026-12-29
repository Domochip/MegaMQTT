#ifndef MockOneWire_h
#define MockOneWire_h

#include <Arduino.h>
#include <vector>

//Simulated 1-Wire temperature sensor
struct MockSensor
{
  uint8_t rom[8];
  uint8_t scratchPad[9];
  bool corrupted; //scratchpad is sent with a wrong CRC
};

class OneWire
{
  size_t _searchPos = 0;
  size_t _readPos = 0;
  MockSensor *_selected = NULL;

public:
  static inline std::vector<MockSensor> sensors;

  OneWire(uint8_t) {}
  void begin(uint8_t) {}
  uint8_t reset()
  {
    _selected = NULL;
    return !sensors.empty();
  }
  void skip() {}
  void select(const uint8_t rom[8])
  {
    for (MockSensor &s : sensors)
      if (!memcmp(s.rom, rom, 8))
        _selected = &s;
  }
  void write(uint8_t) { _readPos = 0; }
  uint8_t read()
  {
    if (!_selected || _readPos > 8)
      return 0xFF;
    uint8_t value = _selected->scratchPad[_readPos++];
    return (_readPos == 9 && _selected->corrupted) ? value ^ 0xFF : value;
  }
  void reset_search() { _searchPos = 0; }
  bool search(uint8_t *rom)
  {
    if (_searchPos >= sensors.size())
    {
      _searchPos = 0;
      return false;
    }
    memcpy(rom, sensors[_searchPos++].rom, 8);
    return true;
  }
  static uint8_t crc8(const uint8_t *data, uint8_t len)
  {
    uint8_t crc = 0;
    while (len--)
    {
      uint8_t b = *data++;
      for (uint8_t i = 8; i; i--)
      {
        uint8_t mix = (crc ^ b) & 0x01;
        crc >>= 1;
        if (mix)
          crc ^= 0x8C;
        b >>= 1;
      }
    }
    return crc;
  }
};

#endif
