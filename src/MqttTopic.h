#ifndef MqttTopic_h
#define MqttTopic_h

#include <Arduino.h>

//topic (under baseTopic) which contains online or offline
#define STATUS_TOPIC "status"

//build "baseTopic/topic" into buffer (baseTopic can be empty or already ends with '/')
//return false if buffer is too small
bool mqttBuildTopic(char *buffer, size_t bufferSize, const char *baseTopic, const char *topic);

//return the part of topic located after "baseTopic/", or NULL if topic is not under baseTopic
const char *mqttRemoveBaseTopic(const char *topic, const char *baseTopic);

#endif
