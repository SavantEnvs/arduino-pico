// Host implementations behind the shims: a fake clock that advances on every call (so Stream
// timeouts end immediately instead of waiting), deterministic random(), and the fake WiFiUDP.
#include <Arduino.h>
#include <WiFiUdp.h>

HostRP2040 rp2040;
static unsigned long host_ms = 0;
unsigned long millis(void) { return host_ms += 1000; }
unsigned long micros(void) { return host_ms * 1000; }
void delay(unsigned long ms) { host_ms += ms; }
void yield(void) {}
long random(long howbig) { return howbig ? rand() % howbig : 0; }
long random(long lo, long hi) { return hi > lo ? lo + random(hi - lo) : lo; }

namespace hostudp {
std::deque<Datagram> inbox;
std::vector<Datagram> sent;
void reset() { inbox.clear(); sent.clear(); }
}

int WiFiUDP::parsePacket() {
    if (hostudp::inbox.empty()) return 0;
    hostudp::Datagram d = hostudp::inbox.front();
    hostudp::inbox.pop_front();
    _rx = d.data;
    _rxpos = 0;
    _ip = d.ip;
    _port = d.port;
    return (int)_rx.size();
}
int WiFiUDP::read(unsigned char *buf, size_t len) {
    size_t n = _rx.size() - _rxpos;
    if (n > len) n = len;
    memcpy(buf, _rx.data() + _rxpos, n);
    _rxpos += n;
    return (int)n;
}
int WiFiUDP::beginPacket(IPAddress ip, uint16_t port) {
    _tx.data.clear();
    _tx.ip = (uint32_t)ip;
    _tx.port = port;
    return 1;
}
size_t WiFiUDP::write(const uint8_t *buf, size_t len) {
    _tx.data.insert(_tx.data.end(), buf, buf + len);
    return len;
}
int WiFiUDP::endPacket() {
    hostudp::sent.push_back(_tx);
    _tx.data.clear();
    return 1;
}

#include <WiFiClient.h>
namespace hostnet {
std::string rx;
size_t rxpos = 0;
std::string tx;
bool open = false;
void reset(const uint8_t *data, size_t len) {
    rx.assign((const char *)data, len);
    rxpos = 0;
    tx.clear();
    open = false;  // the peer closes after sending its bytes
}
}
