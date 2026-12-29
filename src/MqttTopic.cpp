#include "MqttTopic.h"

static bool needSeparator(const char *baseTopic)
{
    size_t length = strlen(baseTopic);
    return length && baseTopic[length - 1] != '/';
}

bool mqttBuildTopic(char *buffer, size_t bufferSize, const char *baseTopic, const char *topic)
{
    int length = snprintf_P(buffer, bufferSize, needSeparator(baseTopic) ? PSTR("%s/%s") : PSTR("%s%s"), baseTopic, topic);
    return length >= 0 && (size_t)length < bufferSize;
}

const char *mqttRemoveBaseTopic(const char *topic, const char *baseTopic)
{
    size_t length = strlen(baseTopic);
    if (strncmp(topic, baseTopic, length))
        return NULL;
    topic += length;

    if (needSeparator(baseTopic))
    {
        if (topic[0] != '/')
            return NULL;
        topic++;
    }
    return topic;
}
