#include "WebServer.h"

//maximum duration (ms) to receive a complete request
#define REQUEST_TIMEOUT 5000

//Read what the client sends, lets HADevices run meanwhile, and gives up if it takes too long
class ClientSource : public ByteSource
{
private:
    EthernetClient &_client;
    uint32_t _start = millis();
    uint8_t _buffer[64];
    uint8_t _length = 0;
    uint8_t _position = 0;

public:
    ClientSource(EthernetClient &client) : _client(client) {}
    int readByte() override
    {
        while (_position == _length)
        {
            yield();
            if ((uint32_t)(millis() - _start) >= REQUEST_TIMEOUT)
                return -1;
            int count = _client.read(_buffer, sizeof(_buffer)); //-1 : nothing received yet
            if (count == 0)                                     //connection closed
                return -1;
            _position = 0;
            _length = count > 0 ? count : 0;
        }
        return _buffer[_position++];
    }
};

void WebServer::begin(WebServerHandler handler)
{
    _handler = handler;
    _server.begin();
}

bool WebServer::run()
{
    EthernetClient client = _server.available();
    if (!client)
        return false;

    ClientSource source(client);
    HttpRequest request(source);
    bool restartNeeded = _handler(request, client);

    delay(1); //give client time to receive the data
    client.stop();
    return restartNeeded;
}
