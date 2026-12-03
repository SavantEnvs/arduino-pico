// Host fake of WiFiUDP: parsePacket()/read() deliver datagrams queued by the harness (the bytes a
// remote host sent), and everything the server sends is collected in hostudp::sent so a test can
// check it. No sockets.
#pragma once
#include <Arduino.h>
#include <deque>
#include <vector>

namespace hostudp {
struct Datagram {
    std::vector<uint8_t> data;
    uint32_t ip;
    uint16_t port;
};
extern std::deque<Datagram> inbox;
extern std::vector<Datagram> sent;
void reset();
}

class WiFiUDP {
public:
    uint8_t begin(uint16_t) { return 1; }
    void stop() {}
    int parsePacket();
    int read(unsigned char *buf, size_t len);
    IPAddress remoteIP() { return IPAddress(_ip); }
    uint16_t remotePort() { return _port; }
    int beginPacket(IPAddress ip, uint16_t port);
    size_t write(const uint8_t *buf, size_t len);
    int endPacket();
private:
    std::vector<uint8_t> _rx;
    size_t _rxpos = 0;
    uint32_t _ip = 0;
    uint16_t _port = 0;
    hostudp::Datagram _tx;
};
