#ifndef BufferedPrint_h
#define BufferedPrint_h

#include <Arduino.h>

//group small writes, because each write to an EthernetClient sends a packet
class BufferedPrint : public Print
{
private:
  Print &_output;
  char *_buffer;
  size_t _size;
  size_t _length = 0;

public:
  BufferedPrint(Print &output, char *buffer, size_t size) : _output(output), _buffer(buffer), _size(size) {}
  ~BufferedPrint() { send(); }

  using Print::write;
  size_t write(uint8_t c) override
  {
    if (_length == _size)
      send();
    _buffer[_length++] = c;
    return 1;
  }
  size_t write(const uint8_t *data, size_t length) override
  {
    for (size_t i = 0; i < length; i++)
      write(data[i]);
    return length;
  }

  void send()
  {
    if (_length)
      _output.write((const uint8_t *)_buffer, _length);
    _length = 0;
  }
};

#endif
