// Host fake of the TCP client: reads return the bytes queued in hostnet::rx (what the peer sent),
// writes are appended to hostnet::tx. Same public surface the WebServer uses (Stream + connected/stop).
#pragma once
#include <Arduino.h>
#include <memory>
#include <string>

namespace hostnet {
extern std::string rx;      // bytes the remote peer sends, consumed from rxpos
extern size_t rxpos;
extern std::string tx;      // bytes our side wrote
extern bool open;           // connection state
void reset(const uint8_t *data, size_t len);
}

class WiFiClient : public Stream {
public:
    WiFiClient() {}
    virtual ~WiFiClient() {}
    virtual uint8_t connected() { return hostnet::open || hostnet::rxpos < hostnet::rx.size(); }
    virtual operator bool() { return connected(); }
    virtual int available() override { return (int)(hostnet::rx.size() - hostnet::rxpos); }
    virtual int read() override {
        return hostnet::rxpos < hostnet::rx.size() ? (uint8_t)hostnet::rx[hostnet::rxpos++] : -1;
    }
    virtual int read(uint8_t *buf, size_t size) {
        size_t n = hostnet::rx.size() - hostnet::rxpos;
        if (n > size) n = size;
        memcpy(buf, hostnet::rx.data() + hostnet::rxpos, n);
        hostnet::rxpos += n;
        return (int)n;
    }
    virtual int peek() override {
        return hostnet::rxpos < hostnet::rx.size() ? (uint8_t)hostnet::rx[hostnet::rxpos] : -1;
    }
    virtual size_t write(uint8_t c) override { hostnet::tx.push_back((char)c); return 1; }
    virtual size_t write(const uint8_t *buf, size_t size) override {
        hostnet::tx.append((const char *)buf, size);
        return size;
    }
    using Print::write;
    virtual void flush() override {}
    virtual void stop() { hostnet::open = false; }
    IPAddress remoteIP() { return IPAddress(10, 0, 0, 2); }
    uint16_t remotePort() { return 4321; }
    IPAddress localIP() { return IPAddress(10, 0, 0, 1); }
    uint16_t localPort() { return 80; }
    void setNoDelay(bool) {}
};
