#ifndef MockPubSubClient_h
#define MockPubSubClient_h

#include <string>
#include <vector>

//MQTT client which only records subscriptions
class PubSubClient
{
public:
  std::vector<std::string> subscriptions;
  bool subscribe(const char *topic)
  {
    subscriptions.push_back(topic);
    return true;
  }
};

#endif
