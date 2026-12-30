#ifndef MockArduino_h
#define MockArduino_h

//Minimal Arduino API used to run the devices code on a PC

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <strings.h>

typedef uint8_t byte;
typedef bool boolean;

#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

//no PROGMEM on a PC
#define F(s) (s)
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t *)(p))
typedef char __FlashStringHelper;
#define PSTR(s) (s)
#define strcmp_P strcmp
#define strcasecmp_P strcasecmp
#define strncasecmp_P strncasecmp
#define strcpy_P strcpy
#define strcat_P strcat
#define sprintf_P sprintf
#define snprintf_P snprintf
#define strlcpy mockStrlcpy
#define strlcpy_P mockStrlcpy

//same behaviour as Arduino : returns a long
#define round(x) ((x) >= 0 ? (long)((x) + 0.5) : (long)((x)-0.5))

inline size_t mockStrlcpy(char *dst, const char *src, size_t size)
{
  size_t len = strlen(src);
  if (size)
  {
    size_t n = len < size - 1 ? len : size - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
  }
  return len;
}

//state of the simulated board
struct MockBoard
{
  uint32_t now = 0;
  uint8_t level[256] = {0};
  uint8_t mode[256] = {0};
};
inline MockBoard board;

inline unsigned long millis() { return board.now; }
inline void yield() {}
inline void digitalWrite(uint8_t pin, uint8_t value) { board.level[pin] = value ? HIGH : LOW; }
inline int digitalRead(uint8_t pin) { return board.level[pin]; }
inline void pinMode(uint8_t pin, uint8_t mode)
{
  board.mode[pin] = mode;
  if (mode == INPUT_PULLUP)
    board.level[pin] = HIGH;
}

class Print
{
public:
  virtual ~Print() {}
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t *data, size_t length)
  {
    for (size_t i = 0; i < length; i++)
      write(data[i]);
    return length;
  }
  size_t print(const char *s) { return write((const uint8_t *)s, strlen(s)); }
  size_t print(unsigned int v) { return print(std::to_string(v).c_str()); }
};

struct MockSerial
{
  template <typename T>
  void print(T) {}
  template <typename T>
  void println(T) {}
  void println() {}
};
inline MockSerial Serial;

class String
{
  std::string _s;

public:
  String(const char *s = "") : _s(s) {}
  String(unsigned char v) : _s(std::to_string(v)) {}
  String(int v) : _s(std::to_string(v)) {}
  String(long v) : _s(std::to_string(v)) {}
  String(double v, unsigned char decimals = 2)
  {
    char buf[40];
    snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    _s = buf;
  }
  String operator+(const char *s) const { return String((_s + s).c_str()); }
  const char *c_str() const { return _s.c_str(); }
};

#endif
