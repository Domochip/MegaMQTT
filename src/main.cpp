#include <Arduino.h>
#include <avr/boot.h>
#include <avr/wdt.h>
#include <SPI.h>
#include <Ethernet.h>
#include <Dhcp.h>
#include <EEPROM.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include "VerySimpleTimer.h"

#include "WebServer.h"
#include "ConfigCheck.h"
#include "Discovery.h"
#include "EventManager.h"
#include "MqttTopic.h"

#include "HADevice.h"
#include "Light.h"
#include "RollerShutter.h"
#include "DS18B20Bus.h"
#include "PilotWire.h"
#include "DigitalOut.h"

//Web Resources
#include "data/pure-min.css.gz.h"
#include "data/side-menu.css.gz.h"
#include "data/side-menu.js.gz.h"
#include "data/index.html.gz.h"
#include "data/status0.html.gz.h"
#include "data/config0.html.gz.h"

#define VERSION "1.1"

#define DEFAULT_IP "192.168.1.177"

//DHCP requests are blocking, so keep them short and don't repeat them too often when they fail
#define DHCP_TIMEOUT 15000UL
#define DHCP_RESPONSE_TIMEOUT 4000UL
#define DHCP_RETRY_PERIOD 300000UL

//number of TCP retransmissions before considering that the other side is gone (about 6 seconds)
#define TCP_RETRANSMISSION_COUNT 4

//maximum duration of one loop (waiting for network included) before watchdog restarts the Mega
#define MAX_LOOP_DURATION 90000UL

//this size is used to dimension 2 memory allocation :
// - allocation of a globalBuffer for general purpose (including copy of JSON from EEPROM and building HTTP answer packet to send)
//
//During setup(), JSON stored in EEPROM is readed into globalbuffer, then a DynamicJSON is created to parse it
//During webServerCallback() (a new JSON file is POSTed), the new JSON file is in heap (String) and a DynamicJSON using globalbuffer as storage is used to parse the new JSON

#define GLOBAL_BUFFER_AND_JSONDOC_SIZE 1536 //minimum size is 1024 (web answer)

//GLOBAL USAGE
char globalBuffer[GLOBAL_BUFFER_AND_JSONDOC_SIZE];

//CONFIG variables
//config contains infos that need to be retained for Run
struct
{
  struct
  {
    char name[16 + 1] = {0}; //system name (max 16 char)
    IPAddress ip = (uint32_t)0;
  } system;
  struct
  {
    char hostname[32 + 1] = {0};
    uint32_t port = 1883;
    char username[16 + 1] = {0};
    char password[16 + 1] = {0};
    char baseTopic[16 + 1] = {0};
    bool discovery = true; //Home Assistant discovery
  } mqtt;
} config;

//eventManager store events to send to MQTT
EventManager eventManager;

//HADevice variables
uint8_t nbHADevices = 0;
HADevice **haDevices = NULL;

//ETHERNET variables
byte mac[6];
bool dhcpInUse = false;
VerySimpleTimer dhcpRetryTimer;

//WebServer variable
WebServer webServer;

//MQTT variables
//PubSubClient doesn't call yield() while it waits for the answer of the broker, so do it here
class YieldingEthernetClient : public EthernetClient
{
public:
  int available() override
  {
    yield();
    return EthernetClient::available();
  }
};
YieldingEthernetClient mqttEthClient;
PubSubClient mqttClient;
bool needMqttReconnect = false;
VerySimpleTimer mqttReconnectTimer;
//progress of the announce of HADevices, done after each connection
uint8_t announceDevice = 0;
uint8_t announceEntity = 0;

//WATCHDOG variable
uint32_t lastLoopStart = 0;

//---------UTILS---------
//After a watchdog reset, watchdog is still running with a short timeout, so stop it as soon as possible
void disableWatchdogAtStartup() __attribute__((naked, used, section(".init3")));
void disableWatchdogAtStartup()
{
  MCUSR = 0;
  wdt_disable();
}

//Run all HADevices, return true if a time critical operation is in progress
bool runHADevices()
{
  static bool isRunning = false;
  if (isRunning)
    return true;
  isRunning = true;

  bool timeCriticalOperationInProgress = false;
  for (uint8_t i = 0; i < nbHADevices; i++)
    if (haDevices[i])
      timeCriticalOperationInProgress |= haDevices[i]->run();

  isRunning = false;
  return timeCriticalOperationInProgress;
}

//Called by delay() and by Ethernet library while they are waiting
//HADevices never use network directly, so they can continue to work : shutters stop on time and buttons are usable
void yield()
{
  runHADevices();

  //waiting is allowed, but not forever
  if ((uint32_t)(millis() - lastLoopStart) < MAX_LOOP_DURATION)
    wdt_reset();
}

void softwareReset()
{
  wdt_enable(WDTO_15MS);
  while (1)
  {
  }
}

//---------CONFIG---------
bool configReadAndParseFromEEPROM(DynamicJsonDocument &configJSON, char *jsonBuffer, uint16_t jsonBufferSize)
{
  uint16_t i = 0;
  while (i < jsonBufferSize - 1 && EEPROM[i])
  {
    jsonBuffer[i] = EEPROM[i];
    i++;
  }
  jsonBuffer[i] = 0;

  DeserializationError jsonError = deserializeJson(configJSON, (const char *)jsonBuffer);
  if (jsonError)
    Serial.println(F("JSON parsing failed"));
  return !jsonError;
}

void configReadSystemAndMQTT(DynamicJsonDocument &configJSON)
{
  //read System/name
  if (!configJSON[F("System")][F("name")].isNull() && strlen(configJSON[F("System")][F("name")].as<const char *>()) < sizeof(config.system.name))
    strcpy(config.system.name, configJSON[F("System")][F("name")].as<const char *>());
  else
    strcpy_P(config.system.name, PSTR("MegaMQTT"));

  Serial.print(F("[setup][Config] System/name="));
  Serial.println(config.system.name);

  //read System/ip
  if (!configJSON[F("System")][F("ip")].isNull())
  {
    IPAddress tmpIP;
    if (tmpIP.fromString(configJSON[F("System")][F("ip")].as<const char *>()))
      config.system.ip = tmpIP;
  }

  Serial.print(F("[setup][Config] System/ip="));
  config.system.ip.printTo(Serial);
  Serial.println();

  //read MQTT/hostname
  if (!configJSON[F("MQTT")][F("hostname")].isNull() && strlen(configJSON[F("MQTT")][F("hostname")].as<const char *>()) < sizeof(config.mqtt.hostname))
    strcpy(config.mqtt.hostname, configJSON[F("MQTT")][F("hostname")].as<const char *>());

  Serial.print(F("[setup][Config] MQTT/hostname="));
  Serial.println(config.mqtt.hostname);

  //read MQTT/port
  config.mqtt.port = configJSON[F("MQTT")][F("port")] | config.mqtt.port;

  Serial.print(F("[setup][Config] MQTT/port="));
  Serial.println(config.mqtt.port);

  //read MQTT/username
  if (!configJSON[F("MQTT")][F("username")].isNull() && strlen(configJSON[F("MQTT")][F("username")].as<const char *>()) < sizeof(config.mqtt.username))
    strcpy(config.mqtt.username, configJSON[F("MQTT")][F("username")].as<const char *>());

  Serial.print(F("[setup][Config] MQTT/username="));
  Serial.println(config.mqtt.username);

  //read MQTT/password
  if (!configJSON[F("MQTT")][F("password")].isNull() && strlen(configJSON[F("MQTT")][F("password")].as<const char *>()) < sizeof(config.mqtt.password))
    strcpy(config.mqtt.password, configJSON[F("MQTT")][F("password")].as<const char *>());

  Serial.print(F("[setup][Config] MQTT/password="));
  if (strlen(config.mqtt.password))
    Serial.println(F("***"));
  else
    Serial.println();

  //read MQTT/baseTopic
  if (!configJSON[F("MQTT")][F("baseTopic")].isNull() && strlen(configJSON[F("MQTT")][F("baseTopic")].as<const char *>()) < sizeof(config.mqtt.baseTopic))
    strcpy(config.mqtt.baseTopic, configJSON[F("MQTT")][F("baseTopic")].as<const char *>());
  Serial.print(F("[setup][Config] MQTT/baseTopic="));
  Serial.println(config.mqtt.baseTopic);

  //read MQTT/discovery
  config.mqtt.discovery = configJSON[F("MQTT")][F("discovery")] | config.mqtt.discovery;
  Serial.print(F("[setup][Config] MQTT/discovery="));
  Serial.println(config.mqtt.discovery);
}

void configSaveJsonToEEPROM(const char *json)
{
  uint16_t length = strlen(json);
  for (uint16_t i = 0; i <= length; i++) //ending 0 included
  {
    EEPROM.update(i, json[i]);
    wdt_reset(); //writing EEPROM is slow
  }
}

void configCreateHADevices(DynamicJsonDocument &configJSON)
{
  //if HADevices is in JSON and not empty
  if (!configJSON[F("HADevices")].isNull() && configJSON[F("HADevices")].size())
  {
    //take number of HADevices to create
    nbHADevices = configJSON[F("HADevices")].size();

    //create array of pointer
    haDevices = new HADevice *[nbHADevices];
    //initialize pointers to NULL
    memset(haDevices, 0, nbHADevices * sizeof(HADevice *));

    //for each HADevices
    for (uint8_t i = 0; i < nbHADevices; i++)
    {
      //if device type is Light
      if (!strcmp_P(configJSON[F("HADevices")][i][F("type")].as<const char *>(), PSTR("Light")))
        haDevices[i] = new Light(configJSON[F("HADevices")][i].as<JsonVariant>(), &eventManager); //create a Light
      //if device type is RollerShutter
      else if (!strcmp_P(configJSON[F("HADevices")][i][F("type")].as<const char *>(), PSTR("RollerShutter")))
        haDevices[i] = new RollerShutter(configJSON[F("HADevices")][i].as<JsonVariant>(), &eventManager); //create a RollerShutter
      //if device type is DS18B20Bus
      else if (!strcmp_P(configJSON[F("HADevices")][i][F("type")].as<const char *>(), PSTR("DS18B20Bus")))
        haDevices[i] = new DS18B20Bus(configJSON[F("HADevices")][i].as<JsonVariant>(), &eventManager); //create a DS18B20Bus
      //if device type is PilotWire
      else if (!strcmp_P(configJSON[F("HADevices")][i][F("type")].as<const char *>(), PSTR("PilotWire")))
        haDevices[i] = new PilotWire(configJSON[F("HADevices")][i].as<JsonVariant>(), &eventManager); //create a PilotWire
      //if device type is DigitalOut
      else if (!strcmp_P(configJSON[F("HADevices")][i][F("type")].as<const char *>(), PSTR("DigitalOut")))
        haDevices[i] = new DigitalOut(configJSON[F("HADevices")][i].as<JsonVariant>(), &eventManager); //create a DigitalOut
    }
  }
}

//---------ETHERNET---------
bool ethernetConnect(uint8_t *mac, IPAddress &requestedIP)
{
  Serial.print(F("[EthernetConnect] Starting with MAC="));
  sprintf_P(globalBuffer, PSTR("%02X:%02X:%02X:%02X:%02X:%02X"), mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  Serial.print(globalBuffer);

  //if no requestedIP configured
  if (!requestedIP[0] && !requestedIP[1] && !requestedIP[2] && !requestedIP[3])
  {
    Serial.println(F(" and DHCP"));
    //try DHCP
    if (Ethernet.begin(mac, DHCP_TIMEOUT, DHCP_RESPONSE_TIMEOUT) == 0)
    {
      //if DHCP failed, use default IP
      requestedIP.fromString(DEFAULT_IP);
      Serial.print(F("[EthernetConnect] DHCP failed, switch to default IP ("));
      requestedIP.printTo(Serial);
      Serial.println(')');
      Ethernet.begin(mac, requestedIP);
    }
    else
    {
      dhcpInUse = true;
      Serial.print(F("[EthernetConnect] Got IP : "));
      Ethernet.localIP().printTo(Serial);
      Serial.println();
    }
  }
  else
  {
    Serial.print(F(" and ip="));
    requestedIP.printTo(Serial);
    Serial.println();
    Ethernet.begin(mac, requestedIP);
  }

  if (Ethernet.hardwareStatus() == EthernetNoHardware)
  {
    Serial.println(F("[EthernetConnect] Ethernet shield not found!!! Restart..."));
    softwareReset();
  }

  Ethernet.setRetransmissionCount(TCP_RETRANSMISSION_COUNT);

  if (Ethernet.linkStatus() == LinkOFF)
    Serial.println(F("[EthernetConnect] Ethernet cable is not connected."));

  return Ethernet.linkStatus() != LinkOFF;
}

//Renew DHCP lease when needed (may block up to DHCP_TIMEOUT)
void ethernetMaintain()
{
  if (!dhcpInUse)
    return;

  //if last renewal failed, wait before trying again
  if (dhcpRetryTimer.isActive() && !dhcpRetryTimer.isTimeoutOver())
    return;

  IPAddress previousIP = Ethernet.localIP();

  switch (Ethernet.maintain())
  {
  case DHCP_CHECK_RENEW_FAIL:
  case DHCP_CHECK_REBIND_FAIL:
    Serial.println(F("[EthernetMaintain] DHCP renewal failed"));
    dhcpRetryTimer.setOnceTimeout(DHCP_RETRY_PERIOD);
    break;
  case DHCP_CHECK_RENEW_OK:
  case DHCP_CHECK_REBIND_OK:
    Serial.print(F("[EthernetMaintain] DHCP renewed : "));
    Ethernet.localIP().printTo(Serial);
    Serial.println();
    //connections opened with the previous IP are dead
    if (Ethernet.localIP() != previousIP)
      mqttClient.disconnect();
    break;
  }
}

//---------WEBSERVER---------
void webServerCallback(EthernetClient &webClient, bool isPOSTRequest, const char *requestURI, bool isFileContentReceived, const char *fileContent)
{
  //if GET request
  if (!isPOSTRequest)
  {

    //look for the right URI and :
    // - put header into globalBuffer
    // - set content pointer into contentPtr
    // - set content size into contentSize
    // - do not return 404

    bool return404 = true;
    const uint8_t *contentPtr = NULL;
    uint16_t contentSize = 0;

    if (!strcmp_P(requestURI, PSTR("/pure-min.css")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nCache-Control: max-age=604800, public\r\nContent-Type: text/css\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(puremincssgz));
      contentPtr = puremincssgz;
      contentSize = sizeof(puremincssgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/side-menu.css")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nCache-Control: max-age=604800, public\r\nContent-Type: text/css\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(sidemenucssgz));
      contentPtr = sidemenucssgz;
      contentSize = sizeof(sidemenucssgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/side-menu.js")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nCache-Control: max-age=604800, public\r\nContent-Type: text/javascript\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(sidemenujsgz));
      contentPtr = sidemenujsgz;
      contentSize = sizeof(sidemenujsgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nContent-Type: text/html\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(indexhtmlgz));
      contentPtr = indexhtmlgz;
      contentSize = sizeof(indexhtmlgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/status0.html")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nContent-Type: text/html\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(status0htmlgz));
      contentPtr = status0htmlgz;
      contentSize = sizeof(status0htmlgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/config0.html")))
    {
      //build Header
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nContent-Type: text/html\r\nContent-Encoding: gzip\r\nContent-Length: %d\r\n\r\n"), (uint16_t)sizeof(config0htmlgz));
      contentPtr = config0htmlgz;
      contentSize = sizeof(config0htmlgz);
      return404 = false;
    }
    else if (!strcmp_P(requestURI, PSTR("/gs0")))
    {
      unsigned long minutes = millis() / 60000;
      uint16_t jsonSize;

      //define size of resultantJSON
      sprintf_P(globalBuffer, PSTR("{\"n\":\"%s\",\"b\":\"%s\",\"u\":\"%ud%02uh%02um\"}"), config.system.name, VERSION, (uint16_t)(minutes / 1440), (uint16_t)(minutes / 60 % 24), (uint16_t)(minutes % 60));
      jsonSize = strlen(globalBuffer);
      //build Header+Content
      sprintf_P(globalBuffer, PSTR("HTTP/1.1 200 OK\r\nConnection: close\r\nAccept-Ranges: none\r\nCache-Control: no-cache\r\nContent-Type: text/json\r\nContent-Length: %d\r\n\r\n"), jsonSize);
      sprintf_P(globalBuffer + strlen(globalBuffer), PSTR("{\"n\":\"%s\",\"b\":\"%s\",\"u\":\"%ud%02uh%02um\"}"), config.system.name, VERSION, (uint16_t)(minutes / 1440), (uint16_t)(minutes / 60 % 24), (uint16_t)(minutes % 60));
      return404 = false;
    }

    //Answer to the client
    if (!return404)
    {
      //Send Header
      webClient.write(globalBuffer, strlen(globalBuffer));

      //Then Send Content
      for (uint16_t pos = 0; pos < contentSize; pos += 1024)
      {
        memcpy_P(globalBuffer, contentPtr + pos, ((pos + 1024) < contentSize) ? 1024 : (contentSize - pos));
        webClient.write(globalBuffer, ((pos + 1024) < contentSize) ? 1024 : (contentSize - pos));
      }
    }
    else
    {
      //build 404 answer
      strcpy_P(globalBuffer, PSTR("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\nAccept-Ranges: none\r\n\r\n"));
      //Send it
      webClient.write(globalBuffer, strlen(globalBuffer));
    }

    delay(1);         //give webClient time to receive the data
    webClient.stop(); //close the connection
  }
  else //else that is a POST request
  {
    //if JSON Config file POSTed
    if (!strcmp_P(requestURI, PSTR("/conf")))
    {
      //if file is incomplete or can't be read back from EEPROM
      if (!isFileContentReceived || strlen(fileContent) >= sizeof(globalBuffer))
      {
        Serial.println(F("[WebServerCallback] JSON Config file is incomplete or too big"));
        webClient.println(F("HTTP/1.1 400 Bad Request\r\n\r\nJSON Config file is incomplete or too big"));
        return;
      }

      struct GlobalBufferAllocator
      {
        void *allocate(size_t n)
        {
          if (n > GLOBAL_BUFFER_AND_JSONDOC_SIZE)
          {
            Serial.println(F("GlobalBufferAllocator can't go over globalBuffer size"));
            softwareReset();
          }
          return (void *)globalBuffer;
        }
        void deallocate(void *p) {}
      };
      typedef BasicJsonDocument<GlobalBufferAllocator> JsonDocumentInGlobalBuffer;

      //Try to deserialize it
      JsonDocumentInGlobalBuffer configJSONInGlobalBuffer(GLOBAL_BUFFER_AND_JSONDOC_SIZE); //Warning : Heap already has fileContent and will get this JSON too...
      DeserializationError jsonError = deserializeJson(configJSONInGlobalBuffer, fileContent);
      //if deserialization succeed
      if (!jsonError)
      {
        char configError[CONFIG_ERROR_SIZE];
        if (!checkConfig(configJSONInGlobalBuffer.as<JsonVariantConst>(), configError))
        {
          Serial.print(F("[WebServerCallback] JSON Config file refused : "));
          Serial.println(configError);
          webClient.print(F("HTTP/1.1 400 Bad Request\r\n\r\n"));
          webClient.println(configError);
          return;
        }

        Serial.println(F("[WebServerCallback] Save JSON to EEPROM"));

        //Save JSON to EEPROM
        configSaveJsonToEEPROM(fileContent);

        //Answer to the webClient
        webClient.println(F("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\nJSON Config file saved"));

        delay(1);         //give webClient time to receive the data
        webClient.stop(); //close the connection

        Serial.println(F("[WebServerCallback] Reboot"));
        softwareReset();
      }
      else
      {
        Serial.print(F("[WebServerCallback] Received JSON Config file parse failed : "));
        Serial.println(jsonError.f_str());
        webClient.print(F("HTTP/1.1 400 Bad Request\r\n\r\nJSON Config file parse failed : "));
        webClient.println(jsonError.f_str());
      }
    }
    else
      webClient.print(F("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
  }
}

//---------MQTT---------
// Connect then Subscribe to MQTT
bool mqttConnect()
{
  if (Ethernet.linkStatus() == LinkOFF)
    return false;

  //Generate CLientID
  char clientID[18];
  sprintf_P(clientID, PSTR("%02x:%02x:%02x:%02x:%02x:%02x"), mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  //Connect (broker will publish offline itself if connection is lost)
  char statusTopic[sizeof(config.mqtt.baseTopic) + sizeof(STATUS_TOPIC)];
  mqttBuildTopic(statusTopic, sizeof(statusTopic), config.mqtt.baseTopic, STATUS_TOPIC);
  const bool useLogin = config.mqtt.username[0];
  mqttClient.connect(clientID, useLogin ? config.mqtt.username : NULL, useLogin ? config.mqtt.password : NULL, statusTopic, 0, true, "offline");

  //Subscribe to needed topic
  if (mqttClient.connected())
  {
    mqttClient.publish(statusTopic, "online", true);

    //announce all HADevices again
    announceDevice = 0;
    announceEntity = 0;

    for (uint8_t i = 0; i < nbHADevices; i++)
      if (haDevices[i])
        haDevices[i]->mqttSubscribe(mqttClient, config.mqtt.baseTopic);
  }

  return mqttClient.connected();
}

void mqttCallback(char *topic, uint8_t *payload, unsigned int length)
{
  const char *relevantPartOfTopic = mqttRemoveBaseTopic(topic, config.mqtt.baseTopic);
  if (!relevantPartOfTopic)
    return;

  bool messageHandled = false;

  for (uint8_t i = 0; i < nbHADevices && !messageHandled; i++)
    if (haDevices[i])
      messageHandled = haDevices[i]->mqttCallback(relevantPartOfTopic, payload, length);
}

//Announce HADevices to Home Assistant and publish their current state, one message at a time
void mqttAnnounce()
{
  if (announceDevice >= nbHADevices)
    return;

  HADevice *device = haDevices[announceDevice];

  if (device && config.mqtt.discovery)
  {
    char nodeId[22];
    sprintf_P(nodeId, PSTR("megamqtt_%02x%02x%02x%02x%02x%02x"), mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    DiscoveryContext context = {nodeId, config.system.name, VERSION, config.mqtt.baseTopic};
    char topic[DISCOVERY_TOPIC_SIZE];

    DiscoveryResult result = buildDiscovery(*device, announceEntity, context, topic, globalBuffer, sizeof(globalBuffer));
    if (result != DiscoveryNoMoreEntity)
    {
      announceEntity++;
      //message is bigger than PubSubClient buffer, so send it in multiple parts
      size_t length = strlen(globalBuffer);
      if (result == DiscoveryTooBig || !mqttClient.beginPublish(topic, length, true) || mqttClient.write((const uint8_t *)globalBuffer, length) != length || !mqttClient.endPublish())
      {
        Serial.print(F("[MQTTAnnounce] Discovery failed : "));
        Serial.println(device->getId());
      }
      return;
    }
  }

  if (device)
    device->publishCurrentState();
  announceDevice++;
  announceEntity = 0;
}

bool mqttStart()
{
  //setup MQTT client (PubSubClient)
  mqttClient.setClient(mqttEthClient).setServer(config.mqtt.hostname, config.mqtt.port).setCallback(mqttCallback);

  //Then connect
  if (mqttConnect())
    return true;

  return false;
}

void mqttRun()
{
  //If MQTT need to be reconnected
  if (needMqttReconnect)
  {
    needMqttReconnect = false;
    Serial.println(F("[MQTTRun] Reconnection"));
    if (mqttConnect())
      Serial.println(F("[MQTTRun] Reconnection : OK"));
    else
      Serial.println(F("[MQTTRun] Reconnection : Failed"));
  }

  //if MQTT not connected and reconnect timer not started
  if (!mqttClient.connected() && !mqttReconnectTimer.isActive())
  {
    Serial.println(F("[MQTTRun] Disconnected"));
    //set Timer to reconnect after 20 or 60 sec (Eth connected or not)
    mqttReconnectTimer.setOnceTimeout((Ethernet.linkStatus() != LinkOFF) ? 20000 : 60000);
  }

  //Run mqttReconnectTimer
  if (mqttReconnectTimer.isTimeoutOver())
    needMqttReconnect = true;

  //Run mqttClient
  mqttClient.loop();
}

//---------SETUP---------
void setup()
{
  //Start serial
  Serial.begin(115200);

  //from now, restart if program is stuck
  wdt_enable(WDTO_8S);

  //Create JsonDocument
  DynamicJsonDocument configJSON(GLOBAL_BUFFER_AND_JSONDOC_SIZE);

  //Load JSON from EEPROM
  Serial.println(F("[setup]Config JSON"));
  if (configReadAndParseFromEEPROM(configJSON, globalBuffer, sizeof(globalBuffer)))
  {
    configReadSystemAndMQTT(configJSON);
    Serial.println(F("[setup]Config JSON : OK\n"));
  }
  else
    Serial.println(F("[setup]Config JSON : FAILED\n"));

  //Create Home Automation Objects
  Serial.println(F("[setup]HADevices"));
  configCreateHADevices(configJSON);
  Serial.println(F("[setup]HADevices : Done\n"));

  //Start Ethernet
  Serial.println(F("[setup]Ethernet"));

  //build MAC address based on hidden ATMega2560 serial number
  mac[0] = 0xDE;
  mac[1] = 0xAD;
  mac[2] = 0xBE;
  mac[3] = 0xEF;
  mac[4] = boot_signature_byte_get(0x16);
  mac[5] = boot_signature_byte_get(0x17);

  if (ethernetConnect(mac, config.system.ip))
    Serial.println(F("[setup]Ethernet : OK\n"));
  else
    Serial.println(F("[setup]Ethernet : FAILED\n"));

  //Start WebServer
  Serial.println(F("[setup]WebServer"));
  webServer.begin(webServerCallback);
  Serial.println(F("[setup]WebServer : Started\n"));

  //Start MQTT
  Serial.println(F("[setup]MQTT client"));
  if (mqttStart())
    Serial.println(F("[setup]MQTT client : OK\n"));
  else
    Serial.println(F("[setup]MQTT client : FAILED\n"));
}

//---------LOOP---------
void loop()
{
  lastLoopStart = millis();
  wdt_reset();

  //------------------------HOME AUTOMATION------------------------
  bool timeCriticalOperationInProgress = runHADevices();

  //------------------------WEBSERVER------------------------
  //if no time critical operation is in progress, then execute WebServer operation
  if (!timeCriticalOperationInProgress)
  {
    ethernetMaintain();
    webServer.run();
  }

  //------------------------MQTT------------------------
  mqttRun();
  //publish Events
  EventManager::Event *evtToSend;
  bool publishSucceeded = true;
  //while MQTTconnected and publish works and there is an event to send
  while (mqttClient.connected() && publishSucceeded && (evtToSend = eventManager.available()))
  {
    //build complete topic in globalBuffer : baseTopic + topic in the event
    mqttBuildTopic(globalBuffer, sizeof(globalBuffer), config.mqtt.baseTopic, evtToSend->topic);
    //publish
    if ((publishSucceeded = mqttClient.publish(globalBuffer, evtToSend->payload, true)))
      evtToSend->sent = true; //if that works, then tag event as sent
    else
      evtToSend->retryLeft--; //else decrease retry count
  }
  //when all events are sent, continue to announce HADevices
  if (mqttClient.connected() && publishSucceeded)
    mqttAnnounce();
}