#ifndef MockEEPROM_h
#define MockEEPROM_h

#include <cstdint>
#include <cstring>

struct MockEEPROM
{
  uint8_t data[4096];
  MockEEPROM() { memset(data, 0xFF, sizeof(data)); } //never written
  uint8_t read(int address) { return data[address]; }
  void update(int address, uint8_t value) { data[address] = value; }
};
inline MockEEPROM EEPROM;

#endif
