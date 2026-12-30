#ifndef WebServer_h
#define WebServer_h

#include <Ethernet.h>
#include "HttpRequest.h"

//answer to a request, return true if the Mega must restart after
typedef bool (*WebServerHandler)(HttpRequest &request, Print &client);

class WebServer
{
private:
  EthernetServer _server;
  WebServerHandler _handler = NULL;

public:
  WebServer() : _server(80) {}
  void begin(WebServerHandler handler);
  bool run(); //return what the handler returned
};

#endif
