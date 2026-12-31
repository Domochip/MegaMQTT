#include <unity.h>
#include "TestHelpers.h"
#include "ConfigStorage.h"
#include "DigitalOut.h"
#include "DS18B20Bus.h"
#include "RollerShutter.h"
#include "WebInterface.h"

struct TextSource : ByteSource
{
  std::string text;
  size_t position = 0;
  int readByte() override { return position < text.size() ? (uint8_t)text[position++] : -1; }
};
struct TextPrint : Print
{
  std::string text;
  size_t write(uint8_t c) override
  {
    text += (char)c;
    return 1;
  }
};

EventManager evtMgr;
HADevice *devices[3] = {NULL};
alignas(16) char buffer[16384]; //JSON documents are bigger on a PC
const uint8_t page[] = {1, 0, 2};
WebContext context;
bool restart;

//return complete answer to a request
std::string ask(const std::string &text)
{
  TextSource source;
  source.text = text;
  TextPrint client;
  HttpRequest request(source);
  restart = handleWebRequest(request, client, context);
  return client.text;
}
std::string post(const char *uri, const std::string &body, const char *headers = "Content-Type: application/json\r\n")
{
  return ask(std::string("POST ") + uri + " HTTP/1.1\r\n" + headers + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
}
std::string get(const char *uri, const char *headers = "") { return ask(std::string("GET ") + uri + " HTTP/1.1\r\n" + headers + "\r\n"); }
std::string bodyOf(const std::string &answer)
{
  size_t position = answer.find("\r\n\r\n");
  return position == std::string::npos ? "no body" : answer.substr(position + 4);
}
std::string statusOf(const std::string &answer) { return answer.substr(0, answer.find("\r\n")); }
std::string stored() { return (const char *)EEPROM.data; }
void store(const char *json) { memcpy(EEPROM.data, json, strlen(json) + 1); }

#define ASSERT_TEXT(expected, text) TEST_ASSERT_EQUAL_STRING(expected, (text).c_str())

void setUp()
{
  context = {page, sizeof(page), "Mega \"1\"", "1.1", "192.168.1.177", true, "", "", devices, 3, buffer, sizeof(buffer)};
  EEPROM = MockEEPROM();
  takeEvents(evtMgr);
}
void tearDown() {}

void test_page()
{
  std::string answer = get("/?x=1");
  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(answer));
  TEST_ASSERT_TRUE(answer.find("Content-Encoding: gzip\r\nContent-Length: 3\r\n\r\n") != std::string::npos);
  TEST_ASSERT_TRUE(bodyOf(answer) == std::string("\1\0\2", 3));
}

void test_incorrect_requests()
{
  ASSERT_TEXT("HTTP/1.1 404 Not Found", statusOf(get("/conf")));
  ASSERT_TEXT("HTTP/1.1 404 Not Found", statusOf(get(("/" + std::string(500, 'a')).c_str())));
  ASSERT_TEXT("HTTP/1.1 404 Not Found", statusOf(post("/status", "{}")));
  ASSERT_TEXT("HTTP/1.1 405 Method Not Allowed", statusOf(ask("OPTIONS /command HTTP/1.1\r\n\r\n")));
  for (const char *text : {"", "GET", "GET / HTTP/1.1\r\n", "GET / HTTP/1.1\r\nHost: a", "\r\n\r\n"})
    ASSERT_TEXT("HTTP/1.1 400 Bad Request", statusOf(ask(text)));
}

void test_status()
{
  runFor(*devices[2], 500); //pause before closing
  std::string answer = get("/status");
  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(answer));
  ASSERT_TEXT(R"({"system":{"name":"Mega \"1\"","version":"1.1","ip":"192.168.1.177","uptime":3,"mqtt":true},"devices":[)"
              R"({"id":"D\"0","type":"DigitalOut","state":0},{"id":"VR0","type":"RollerShutter","ready":false,"moving":"down"}]})",
              bodyOf(answer));
}

void test_status_shutter()
{
  runFor(*devices[2], 10001);
  sendMessage(*devices[2], "VR0/command", "50");
  runFor(*devices[2], 500 + 2000);
  TEST_ASSERT_TRUE(get("/status").find(R"({"id":"VR0","type":"RollerShutter","ready":true,"state":20,"moving":"up"})") != std::string::npos);
  //stopped by the web page
  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(post("/command", R"({"id":"VR0","command":"s"})")));
  TEST_ASSERT_TRUE(get("/status").find(R"({"id":"VR0","type":"RollerShutter","ready":true,"state":20})") != std::string::npos);
}

void test_status_not_initialized()
{
  DynamicJsonDocument doc(256);
  createDevice<DigitalOut>("{\"id\":\"BAD\",\"pin\":1}", evtMgr)->getStatus(doc.to<JsonObject>());
  std::string json;
  serializeJson(doc, json);
  ASSERT_TEXT(R"({"id":"BAD","error":true})", json);
}

void test_command()
{
  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(post("/command", R"({"id":"D\"0","command":"1"})")));
  TEST_ASSERT_EQUAL(HIGH, board.level[2]);
  ASSERT_EVENTS("D\"0/state=1", evtMgr);
  post("/command", R"({"id":"D\"0","command":"0"})");
  TEST_ASSERT_EQUAL(LOW, board.level[2]);
  ASSERT_TEXT("HTTP/1.1 404 Not Found", statusOf(post("/command", R"({"id":"X","command":"1"})")));
  for (const char *body : {"{}", "[]", R"({"id":"D\"0"})", R"({"id":"D\"0","command":1})", "{", ""})
    ASSERT_TEXT("HTTP/1.1 400 Bad Request", statusOf(post("/command", body)));
}

//a form of another web site can only send these types
void test_other_sites_refused()
{
  for (const char *headers : {"", "Content-Type: text/plain\r\n", "Content-Type: application/x-www-form-urlencoded\r\n", "Content-Type: multipart/form-data\r\n"})
    ASSERT_TEXT("HTTP/1.1 415 Unsupported Media Type", statusOf(post("/command", R"({"id":"D\"0","command":"1"})", headers)));
  TEST_ASSERT_EQUAL(LOW, board.level[2]);
}

void test_authentication()
{
  context.webPassword = "secret";
  std::string answer = get("/");
  ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(answer));
  TEST_ASSERT_TRUE(answer.find("\r\nWWW-Authenticate: Basic realm=\"MegaMQTT\"") != std::string::npos);
  for (const char *uri : {"/status", "/config", "/x"})
    ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(get(uri)));
  ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(post("/command", R"({"id":"D\"0","command":"1"})")));
  ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(post("/config", "{}")));
  TEST_ASSERT_EQUAL(LOW, board.level[2]);

  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(get("/", "authorization: Basic YWRtaW46c2VjcmV0\r\n")));
  ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(get("/", "Authorization: Basic YWRtaW46U2VjcmV0\r\n"))); //Secret
  ASSERT_TEXT("HTTP/1.1 401 Unauthorized", statusOf(get("/", "Authorization: Basic \r\n")));
}

//expected values come from the base64 command
void test_authorization_values()
{
  TEST_ASSERT_TRUE(isAuthorized("", ""));
  TEST_ASSERT_TRUE(isAuthorized("Basic YWRtaW46YQ==", "a"));
  TEST_ASSERT_TRUE(isAuthorized("Basic YWRtaW46YWI=", "ab"));
  TEST_ASSERT_TRUE(isAuthorized("Basic YWRtaW46w6nDqcO/Pz4=", "ééÿ?>"));
  TEST_ASSERT_TRUE(isAuthorized("Basic YWRtaW46QUJDREVGR0hJSktMTU5PUA==", "ABCDEFGHIJKLMNOP"));
  TEST_ASSERT_FALSE(isAuthorized("Basic YWRtaW46YQ==", "b"));
  TEST_ASSERT_FALSE(isAuthorized("Basic YWRtaW46YQ==x", "a"));
  TEST_ASSERT_FALSE(isAuthorized("Digest YWRtaW46YQ==", "a"));
}

void test_config_read()
{
  ASSERT_TEXT("{}", bodyOf(get("/config"))); //EEPROM never written
  context.webPassword = "";
  context.mqttPassword = "mqttpw";
  store(R"({"System":{"name":"n","password":"toolongtobeusedbythemega"},"MQTT":{"hostname":"h","password":"mqttpw"},"HADevices":[]})");
  ASSERT_TEXT(R"({"System":{"name":"n"},"MQTT":{"hostname":"h","password":true},"HADevices":[]})", bodyOf(get("/config")));
}

void test_config_save()
{
  std::string answer = post("/config", "{ \"System\": {\"name\":\"n\"},\n \"MQTT\": {\"hostname\":\"h\"} }\n");
  ASSERT_TEXT("HTTP/1.1 200 OK", statusOf(answer));
  TEST_ASSERT_TRUE(restart);
  ASSERT_TEXT(R"({"System":{"name":"n"},"MQTT":{"hostname":"h"}})", stored());
}

void test_config_passwords()
{
  //true : unchanged
  context.mqttPassword = "mqttpw";
  post("/config", R"({"System":{"name":"n","password":"new"},"MQTT":{"hostname":"h","password":true}})");
  ASSERT_TEXT(R"({"System":{"name":"n","password":"new"},"MQTT":{"hostname":"h","password":"mqttpw"}})", stored());
  //removed
  post("/config", R"({"System":{"name":"n"},"MQTT":{"hostname":"h"}})");
  ASSERT_TEXT(R"({"System":{"name":"n"},"MQTT":{"hostname":"h"}})", stored());
  //no password to keep
  context.mqttPassword = "";
  post("/config", R"({"System":{"name":"n"},"MQTT":{"hostname":"h","password":true}})");
  ASSERT_TEXT(R"({"System":{"name":"n"},"MQTT":{"hostname":"h"}})", stored());
}

void test_config_refused()
{
  store("previous");
  ASSERT_TEXT("System/name must contain 1 to 16 characters", bodyOf(post("/config", "{}")));
  ASSERT_TEXT("System/password is limited to 16 characters", bodyOf(post("/config", R"({"System":{"name":"n","password":"ABCDEFGHIJKLMNOPQ"},"MQTT":{"hostname":"h"}})")));
  ASSERT_TEXT("JSON is incorrect or incomplete", bodyOf(post("/config", R"({"System":{"name":"n"},"MQTT":{"hostname":"h"})")));
  //connection lost before the end
  ASSERT_TEXT("JSON is incorrect or incomplete", bodyOf(ask("POST /config HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: 48\r\n\r\n{\"System\":{\"name\":")));
  context.bufferSize = 64;
  ASSERT_TEXT("Configuration is too big", bodyOf(post("/config", R"({"System":{"name":"n"},"MQTT":{"hostname":"h"}})")));
  TEST_ASSERT_FALSE(restart);
  ASSERT_TEXT("previous", stored());
}

void test_config_size_limit()
{
  const std::string begin = R"({"System":{"name":"n"},"MQTT":{"hostname":"h"},"x":")", end = "\"}";
  std::string biggest = begin + std::string(1535 - begin.size() - end.size(), 'x') + end;
  ASSERT_TEXT("Configuration saved", bodyOf(post("/config", biggest)));
  ASSERT_TEXT(biggest.c_str(), stored());
  TEST_ASSERT_EQUAL(0xFF, EEPROM.data[1536]);
  TEST_ASSERT_TRUE(bodyOf(get("/config")) == biggest); //can be read again

  store("previous");
  ASSERT_TEXT("Configuration is too big", bodyOf(post("/config", begin + std::string(1536 - begin.size() - end.size(), 'x') + end)));
  ASSERT_TEXT("previous", stored());
}

int main()
{
  board.now = 2500;
  devices[0] = createDevice<DigitalOut>("{\"id\":\"D\\\"0\",\"pin\":2}", evtMgr);
  devices[2] = createDevice<RollerShutter>("{\"id\":\"VR0\",\"pins\":[3,4,5,6],\"travelTime\":10}", evtMgr);

  UNITY_BEGIN();
  RUN_TEST(test_page);
  RUN_TEST(test_incorrect_requests);
  RUN_TEST(test_status);
  RUN_TEST(test_status_shutter);
  RUN_TEST(test_status_not_initialized);
  RUN_TEST(test_command);
  RUN_TEST(test_other_sites_refused);
  RUN_TEST(test_authentication);
  RUN_TEST(test_authorization_values);
  RUN_TEST(test_config_read);
  RUN_TEST(test_config_save);
  RUN_TEST(test_config_passwords);
  RUN_TEST(test_config_refused);
  RUN_TEST(test_config_size_limit);
  return UNITY_END();
}
