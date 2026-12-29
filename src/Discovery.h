#ifndef Discovery_h
#define Discovery_h

#include <Arduino.h>
#include "HADevice.h"

//Home Assistant MQTT discovery
//https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery

#define DISCOVERY_TOPIC_SIZE 128

struct DiscoveryContext
{
  const char *nodeId; //unique identifier of this Mega (only a-z A-Z 0-9 _ -)
  const char *name;
  const char *version;
  const char *baseTopic;
};

enum DiscoveryResult
{
  DiscoveryOK,
  DiscoveryNoMoreEntity,
  DiscoveryTooBig
};

//build discovery message of an entity
DiscoveryResult buildDiscovery(HADevice &device, uint8_t index, const DiscoveryContext &context, char (&topic)[DISCOVERY_TOPIC_SIZE], char *payload, size_t payloadSize);

#endif
