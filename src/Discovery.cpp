#include "Discovery.h"
#include "MqttTopic.h"

#define DISCOVERY_JSON_SIZE 1280

//copy id, replacing characters refused by Home Assistant by _ and their hexadecimal code
static void encodeId(char *buffer, size_t bufferSize, const char *id)
{
    size_t length = 0;
    for (; *id && length + 4 <= bufferSize; id++)
    {
        if (isalnum((unsigned char)*id) || *id == '_' || *id == '-')
            buffer[length++] = *id;
        else
            length += snprintf_P(buffer + length, bufferSize - length, PSTR("_%02x"), (unsigned char)*id);
    }
    buffer[length] = 0;
}

DiscoveryResult buildDiscovery(HADevice &device, uint8_t index, const DiscoveryContext &context, char (&topic)[DISCOVERY_TOPIC_SIZE], char *payload, size_t payloadSize)
{
    if (!device.isInitialized())
        return DiscoveryNoMoreEntity;

    DynamicJsonDocument doc(DISCOVERY_JSON_SIZE);
    JsonObject entity = doc.to<JsonObject>();

    char subId[17] = {0};
    const char *componentP = device.describeEntity(index, entity, subId);
    if (!componentP)
        return DiscoveryNoMoreEntity;

    char component[8];
    strlcpy_P(component, componentP, sizeof(component));

    char encodedId[16 * 3 + 1];
    encodeId(encodedId, sizeof(encodedId), device.getId());

    //used for unique id then for topic
    int length = snprintf_P(topic, sizeof(topic), subId[0] ? PSTR("%s_%s_%s") : PSTR("%s_%s"), context.nodeId, encodedId, subId);
    if (length < 0 || (size_t)length >= sizeof(topic))
        return DiscoveryTooBig;
    entity[F("uniq_id")] = topic;

    length = snprintf_P(topic, sizeof(topic), subId[0] ? PSTR("%s %s") : PSTR("%s"), device.getId(), subId);
    entity[F("name")] = topic;

    if (!mqttBuildTopic(topic, sizeof(topic), context.baseTopic, device.getId()))
        return DiscoveryTooBig;
    entity[F("~")] = topic;

    if (!mqttBuildTopic(topic, sizeof(topic), context.baseTopic, STATUS_TOPIC))
        return DiscoveryTooBig;
    entity[F("avty_t")] = topic;

    JsonObject dev = entity.createNestedObject(F("dev"));
    dev[F("ids")] = context.nodeId;
    dev[F("name")] = context.name;
    dev[F("mdl")] = F("MegaMQTT");
    dev[F("mf")] = F("Domochip");
    dev[F("sw")] = context.version;

    if (doc.overflowed() || measureJson(doc) >= payloadSize)
        return DiscoveryTooBig;
    serializeJson(doc, payload, payloadSize);

    length = snprintf_P(topic, sizeof(topic), subId[0] ? PSTR("homeassistant/%s/%s/%s_%s/config") : PSTR("homeassistant/%s/%s/%s/config"), component, context.nodeId, encodedId, subId);
    if (length < 0 || (size_t)length >= sizeof(topic))
        return DiscoveryTooBig;

    return DiscoveryOK;
}
