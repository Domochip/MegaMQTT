#ifndef ConfigCheck_h
#define ConfigCheck_h

#include <Arduino.h>
#include <ArduinoJson.h>

#define CONFIG_ERROR_SIZE 80

//check a complete JSON configuration before saving it
//return false and fill error with the first problem found
bool checkConfig(JsonVariantConst config, char (&error)[CONFIG_ERROR_SIZE]);

#endif
