#ifndef WebInterface_h
#define WebInterface_h

#include <Arduino.h>
#include "HADevice.h"
#include "HttpRequest.h"

//GET  /        : web page
//GET  /status  : state of the system and of all HADevices
//POST /command : {"id":"L0","command":"1"} same commands as MQTT
//GET  /config  : configuration, passwords are replaced by true
//POST /config  : check then save configuration, a password set to true is unchanged
//POST requests must have "Content-Type: application/json" : other web sites can't send them without the approval of the Mega

#define WEB_USERNAME "admin"

struct WebContext
{
  //web page, gzipped and in PROGMEM
  const uint8_t *page;
  uint16_t pageSize;

  const char *name;
  const char *version;
  const char *ip;
  bool mqttConnected;
  const char *webPassword; //empty : no authentication
  const char *mqttPassword;

  HADevice **devices;
  uint8_t nbDevices;

  char *buffer; //working memory
  size_t bufferSize;
};

//check Authorization header (Basic authentication)
bool isAuthorized(const char *authorization, const char *password);

//answer to a request, return true if the Mega must restart to use a new configuration
bool handleWebRequest(HttpRequest &request, Print &client, const WebContext &context);

#endif
