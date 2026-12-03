// Host fake of the TCP listener: accept() hands out a WiFiClient over hostnet (one connection per
// fuzz input).
#pragma once
#include <WiFiClient.h>

class WiFiServer {
public:
    using ClientType = WiFiClient;
    WiFiServer(IPAddress, uint16_t) {}
    WiFiServer(uint16_t) {}
    void begin() {}
    void begin(uint16_t) {}
    void close() {}
    void stop() {}
    void setNoDelay(bool) {}
    bool hasClientData() { return false; }
    bool hasMaxPendingClients() { return false; }
    WiFiClient accept() { return WiFiClient(); }
};
