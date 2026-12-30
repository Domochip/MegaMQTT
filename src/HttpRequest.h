#ifndef HttpRequest_h
#define HttpRequest_h

#include <Arduino.h>

//source of bytes received from the web client
class ByteSource
{
public:
  //wait for next byte, return -1 if there is no more (connection closed or timeout)
  virtual int readByte() = 0;
};

//HTTP request : only what is needed is kept, in fixed size buffers
//body isn't stored, it's read by read() and readBytes() (it can be given to deserializeJson)
class HttpRequest
{
public:
  enum Method
  {
    GET,
    POST,
    Other
  };

private:
  ByteSource &_source;
  Method _method = Other;
  char _uri[24] = {0};
  char _authorization[48] = {0};
  bool _isJson = false;
  uint32_t _bodyLeft = 0; //number of bytes of the body not read yet

  bool readLine(char *line, size_t size);
  void parseHeader(char *line);

public:
  HttpRequest(ByteSource &source) : _source(source) {}
  //receive everything except the body, return false if request is incomplete or incorrect
  bool receiveHeaders();

  Method getMethod() { return _method; }
  const char *getUri() { return _uri; } //without parameters
  const char *getAuthorization() { return _authorization; }
  bool isJson() { return _isJson; }

  int read();
  size_t readBytes(char *buffer, size_t length);
  void skipBody();
};

#endif
