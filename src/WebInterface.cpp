#include "WebInterface.h"
#include "BufferedPrint.h"
#include "ConfigCheck.h"
#include "ConfigStorage.h"

//---------JSON document stored in the working memory---------
struct WorkingMemory
{
    char *buffer;
    void *allocate(size_t) { return buffer; } //called once, by the constructor of the document
    void deallocate(void *) {}
};
typedef BasicJsonDocument<WorkingMemory> WorkingJsonDocument;

//---------ANSWERS---------
static void printHeaders(Print &output, const __FlashStringHelper *status, const __FlashStringHelper *contentType)
{
    output.print(F("HTTP/1.1 "));
    output.print(status);
    output.print(F("\r\nConnection: close\r\nCache-Control: no-cache\r\nX-Frame-Options: DENY\r\nContent-Type: "));
    output.print(contentType);
    output.print(F("\r\n"));
}

template <typename T>
static void sendText(Print &client, const __FlashStringHelper *status, T text)
{
    char buffer[128];
    BufferedPrint output(client, buffer, sizeof(buffer));
    printHeaders(output, status, F("text/plain"));
    output.print(F("\r\n"));
    output.print(text);
}

static void sendPage(Print &client, const WebContext &context)
{
    BufferedPrint output(client, context.buffer, context.bufferSize);
    printHeaders(output, F("200 OK"), F("text/html"));
    output.print(F("Content-Encoding: gzip\r\nContent-Length: "));
    output.print(context.pageSize);
    output.print(F("\r\n\r\n"));
    for (uint16_t i = 0; i < context.pageSize; i++)
        output.write((uint8_t)pgm_read_byte(context.page + i));
}

static void sendStatus(Print &client, const WebContext &context)
{
    BufferedPrint output(client, context.buffer, context.bufferSize);
    printHeaders(output, F("200 OK"), F("application/json"));
    output.print(F("\r\n{\"system\":"));

    StaticJsonDocument<512> json; //enough for 15 temperature sensors on the same bus
    json[F("name")] = context.name;
    json[F("version")] = context.version;
    json[F("ip")] = context.ip;
    json[F("uptime")] = millis() / 1000;
    json[F("mqtt")] = context.mqttConnected;
    serializeJson(json, output);

    output.print(F(",\"devices\":["));
    bool first = true;
    for (uint8_t i = 0; i < context.nbDevices; i++)
    {
        if (!context.devices[i])
            continue;
        if (!first)
            output.print(F(","));
        first = false;

        json.clear();
        context.devices[i]->getStatus(json.to<JsonObject>());
        serializeJson(json, output);
    }
    output.print(F("]}"));
}

//---------PASSWORDS---------
static void hidePassword(JsonVariant section, const char *password)
{
    if (password[0])
        section[F("password")] = true;
    else
        section.remove(F("password"));
}

static void restorePassword(JsonVariant section, const char *password)
{
    JsonVariant value = section[F("password")];
    if (!value.is<bool>())
        return;
    if (value.as<bool>() && password[0])
        section[F("password")] = const_cast<char *>(password); //not const to be copied, as it will be when read from EEPROM
    else
        section.remove(F("password"));
}

static void base64Encode(const char *text, char *output)
{
    static const char digits[] PROGMEM = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t length = strlen(text);
    for (size_t i = 0; i < length; i += 3)
    {
        uint32_t bits = (uint32_t)(uint8_t)text[i] << 16;
        if (i + 1 < length)
            bits |= (uint16_t)(uint8_t)text[i + 1] << 8;
        if (i + 2 < length)
            bits |= (uint8_t)text[i + 2];
        *output++ = pgm_read_byte(digits + (bits >> 18));
        *output++ = pgm_read_byte(digits + ((bits >> 12) & 63));
        *output++ = i + 1 < length ? pgm_read_byte(digits + ((bits >> 6) & 63)) : '=';
        *output++ = i + 2 < length ? pgm_read_byte(digits + (bits & 63)) : '=';
    }
    *output = 0;
}

bool isAuthorized(const char *authorization, const char *password)
{
    if (!password[0])
        return true;

    char login[sizeof(WEB_USERNAME) + 1 + 16]; //username:password
    if (snprintf_P(login, sizeof(login), PSTR("%s:%s"), WEB_USERNAME, password) >= (int)sizeof(login))
        return false;
    char expected[(sizeof(login) + 2) / 3 * 4 + 1];
    base64Encode(login, expected);

    return !strncasecmp_P(authorization, PSTR("Basic "), 6) && !strcmp(authorization + 6, expected);
}

//---------REQUESTS---------
static void sendConfig(Print &client, const WebContext &context)
{
    WorkingJsonDocument json(context.bufferSize, WorkingMemory{context.buffer});
    ConfigReader reader;
    if (deserializeJson(json, reader))
        json.to<JsonObject>(); //nothing usable is stored
    hidePassword(json[F("System")], context.webPassword);
    hidePassword(json[F("MQTT")], context.mqttPassword);

    char buffer[256];
    BufferedPrint output(client, buffer, sizeof(buffer));
    printHeaders(output, F("200 OK"), F("application/json"));
    output.print(F("\r\n"));
    serializeJson(json, output);
}

static bool saveConfig(Print &client, JsonDocument &json, const WebContext &context)
{
    restorePassword(json[F("System")], context.webPassword);
    restorePassword(json[F("MQTT")], context.mqttPassword);

    if (json.overflowed() || measureJson(json) >= CONFIG_STORAGE_SIZE)
    {
        sendText(client, F("400 Bad Request"), F("Configuration is too big"));
        return false;
    }

    char error[CONFIG_ERROR_SIZE];
    if (!checkConfig(json.as<JsonVariantConst>(), error))
    {
        sendText(client, F("400 Bad Request"), (const char *)error);
        return false;
    }

    ConfigWriter writer;
    serializeJson(json, writer);
    writer.end();
    sendText(client, F("200 OK"), F("Configuration saved"));
    return true;
}

static void executeCommand(Print &client, JsonDocument &json, const WebContext &context)
{
    const char *id = json[F("id")].as<const char *>();
    const char *command = json[F("command")].as<const char *>();
    if (!id || !command)
    {
        sendText(client, F("400 Bad Request"), F("id and command are required"));
        return;
    }

    for (uint8_t i = 0; i < context.nbDevices; i++)
        if (context.devices[i] && !strcmp(context.devices[i]->getId(), id) && context.devices[i]->executeCommand((const uint8_t *)command, strlen(command)))
        {
            sendText(client, F("200 OK"), F("OK"));
            return;
        }

    sendText(client, F("404 Not Found"), F("No HADevice accepts commands with this id"));
}

static bool handlePost(HttpRequest &request, Print &client, const WebContext &context)
{
    const bool isConfig = !strcmp_P(request.getUri(), PSTR("/config"));
    if (!isConfig && strcmp_P(request.getUri(), PSTR("/command")))
    {
        sendText(client, F("404 Not Found"), F("Not found"));
        return false;
    }
    if (!request.isJson())
    {
        sendText(client, F("415 Unsupported Media Type"), F("Content-Type must be application/json"));
        return false;
    }

    WorkingJsonDocument json(context.bufferSize, WorkingMemory{context.buffer});
    DeserializationError error = deserializeJson(json, request);
    request.skipBody();
    if (error)
    {
        if (error == DeserializationError::NoMemory)
            sendText(client, F("400 Bad Request"), F("Configuration is too big"));
        else
            sendText(client, F("400 Bad Request"), F("JSON is incorrect or incomplete"));
        return false;
    }

    if (isConfig)
        return saveConfig(client, json, context);
    executeCommand(client, json, context);
    return false;
}

bool handleWebRequest(HttpRequest &request, Print &client, const WebContext &context)
{
    if (!request.receiveHeaders())
    {
        sendText(client, F("400 Bad Request"), F("Request is incorrect or incomplete"));
        return false;
    }

    if (!isAuthorized(request.getAuthorization(), context.webPassword))
    {
        request.skipBody();
        sendText(client, F("401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"MegaMQTT\", charset=\"UTF-8\""), F("Password required"));
        return false;
    }

    if (request.getMethod() == HttpRequest::POST)
        return handlePost(request, client, context);

    if (request.getMethod() != HttpRequest::GET)
        sendText(client, F("405 Method Not Allowed"), F("Method not allowed"));
    else if (!strcmp_P(request.getUri(), PSTR("/")))
        sendPage(client, context);
    else if (!strcmp_P(request.getUri(), PSTR("/status")))
        sendStatus(client, context);
    else if (!strcmp_P(request.getUri(), PSTR("/config")))
        sendConfig(client, context);
    else
        sendText(client, F("404 Not Found"), F("Not found"));
    return false;
}
