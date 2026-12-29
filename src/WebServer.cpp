#include "WebServer.h"

//maximum duration (ms) to receive a complete request
#define REQUEST_TIMEOUT 5000

//Client which lets HADevices run while a request is received, and which gives up if it takes too long
class RequestClient : public EthernetClient
{
private:
    uint32_t _start = millis();
    bool isTooLong() { return (uint32_t)(millis() - _start) >= REQUEST_TIMEOUT; }

public:
    RequestClient(const EthernetClient &client) : EthernetClient(client) {}
    using EthernetClient::read;
    int read() override
    {
        yield();
        return isTooLong() ? -1 : EthernetClient::read();
    }
    int available() override { return isTooLong() ? 0 : EthernetClient::available(); }
};

WebServer::WebServer() : _webServer(80)
{
    _webServer.begin();
}

void WebServer::begin(WebServerCallbackFunc callback)
{
    _callback = callback;
    _webServer.begin();
};

void WebServer::run()
{
    //take and check if a webClient is there
    RequestClient webClient(_webServer.available());
    if (!webClient)
        return;

    //if it's connected
    if (webClient.connected())
    {
        //-------------------Receive and parse his request-------------------
        bool isRequestHeaderFinished = false;
        bool isPOSTRequest = false;
        String requestURI; //URL requested
        String requestBoundary;
        String fileContent;

        while (webClient.available() && !isRequestHeaderFinished)
        {
            String reqLine = webClient.readStringUntil('\n');

            //DEBUG
            // Serial.print(F("->"));
            // Serial.println(reqLine);
            // Serial.print(F("--+ Length : "));
            // Serial.println(reqLine.length());

            //Parse method and URI
            if (reqLine.endsWith(F(" HTTP/1.1\r")))
            {
                if (reqLine.startsWith(F("GET ")))
                    requestURI = reqLine.substring(4, reqLine.length() - 10);
                if (reqLine.startsWith(F("POST ")))
                {
                    isPOSTRequest = true;
                    requestURI = reqLine.substring(5, reqLine.length() - 10);
                }
            }

            //Parse boundary (if file is POSTed)
            if (isPOSTRequest && reqLine.startsWith(F("Content-Type: multipart/form-data; boundary=")))
            {
                requestBoundary = reqLine.substring(44, reqLine.length() - 1);
            }

            //Does request Header is finished
            if (reqLine.length() == 1 && reqLine[0] == '\r')
                isRequestHeaderFinished = true;
        }

        //Try to receive file content (only for POST request)
        bool isFileContentReceived = false;
        if (isPOSTRequest)
        {
            //look for boundary
            if (webClient.find((char *)requestBoundary.c_str()))
            {
                //then go to next empty line (so skip it)
                webClient.find((char *)"\r\n\r\n");

                //complete requestBoundary to find its end
                requestBoundary = "--" + requestBoundary + "--\r";

                //and finally read file content until boundary end string is found
                while (webClient.available() && !isFileContentReceived)
                {
                    //read content line
                    String dataLine = webClient.readStringUntil('\n');
                    //if it doesn't match end of boundary
                    if (dataLine.compareTo(requestBoundary))
                    {
                        //add it to fileContent with removed \n (in 2 steps to avoid a temporary copy)
                        fileContent += dataLine;
                        fileContent += '\n';
                    }
                    else
                        isFileContentReceived = true; //else end of file content is there
                }
            }
        }

        //DEBUG
        Serial.print(F("[WebServer] Request Method : "));
        Serial.println(isPOSTRequest ? F("POST") : F("GET"));
        Serial.print(F("[WebServer] Request URI : "));
        Serial.println(requestURI);
        if (isPOSTRequest)
        {
            Serial.print(F("[WebServer] POSTed File received : "));
            Serial.println(isFileContentReceived ? F("YES") : F("NO"));
            Serial.print(F("[WebServer] POSTed File content : "));
            Serial.println(fileContent);
        }

        //-------------------Execute CallBack to make request answer-------------------
        if (_callback)
            _callback(webClient, isPOSTRequest, requestURI.c_str(), isFileContentReceived, fileContent.c_str());
    }
    webClient.stop();
};