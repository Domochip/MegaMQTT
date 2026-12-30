#include "HttpRequest.h"

//read a line without its end (\r\n), what is over size is dropped
bool HttpRequest::readLine(char *line, size_t size)
{
    size_t length = 0;
    while (true)
    {
        int c = _source.readByte();
        if (c < 0)
            return false;
        if (c == '\n')
            break;
        if (c != '\r' && length < size - 1)
            line[length++] = c;
    }
    line[length] = 0;
    return true;
}

void HttpRequest::parseHeader(char *line)
{
    char *value = strchr(line, ':');
    if (!value)
        return;
    *value++ = 0;
    while (*value == ' ')
        value++;

    if (!strcasecmp_P(line, PSTR("Authorization")))
        strlcpy(_authorization, value, sizeof(_authorization));
    else if (!strcasecmp_P(line, PSTR("Content-Length")))
        _bodyLeft = strtoul(value, NULL, 10);
    else if (!strcasecmp_P(line, PSTR("Content-Type")))
        _isJson = !strncasecmp_P(value, PSTR("application/json"), 16);
}

bool HttpRequest::receiveHeaders()
{
    char line[96];

    //first line : METHOD URI HTTP/1.1
    if (!readLine(line, sizeof(line)))
        return false;
    char *uri = strchr(line, ' ');
    if (!uri)
        return false;
    *uri++ = 0;
    uri[strcspn(uri, " ?")] = 0;
    strlcpy(_uri, uri, sizeof(_uri));

    if (!strcmp_P(line, PSTR("GET")))
        _method = GET;
    else if (!strcmp_P(line, PSTR("POST")))
        _method = POST;

    //then headers until an empty line
    while (readLine(line, sizeof(line)))
    {
        if (!line[0])
            return true;
        parseHeader(line);
    }
    return false;
}

int HttpRequest::read()
{
    if (!_bodyLeft)
        return -1;

    int c = _source.readByte();
    if (c < 0)
        _bodyLeft = 0;
    else
        _bodyLeft--;
    return c;
}

size_t HttpRequest::readBytes(char *buffer, size_t length)
{
    size_t count = 0;
    int c;
    while (count < length && (c = read()) >= 0)
        buffer[count++] = c;
    return count;
}

void HttpRequest::skipBody()
{
    while (read() >= 0)
        ;
}
