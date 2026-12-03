// Fuzz DNSServer::processNextRequest (libraries/DNSServer/src/DNSServer.cpp), the captive-portal DNS
// server: every datagram it parses comes from the network. The fake WiFiUDP (mayhem/shim) delivers
// the input as UDP datagrams.
//
// Input: byte 0 = configuration (bits 0-1: the domain the server answers for — "*", "", or
// "www.Example.COM"; bit 2: forwarding to 8.8.8.8 on, so non-matching requests are forwarded and
// datagrams "from" 8.8.8.8 take the forward-reply path). Then up to 16 datagrams, each
// [flags][len_hi][len_lo][len bytes]; flags bit 0 = sent by the upstream DNS server.
// A fresh DNSServer is built per input (its constructor resets the forwarder ID counter), so no state
// carries over between inputs.
#include <Arduino.h>
#include <DNSServer.h>
#include <WiFiUdp.h>

static const IPAddress kUpstream(8, 8, 8, 8);
static const IPAddress kClient(192, 168, 4, 2);

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return -1;
    uint8_t cfg = data[0];
    size_t pos = 1;
    hostudp::reset();
    while (pos + 3 <= size && hostudp::inbox.size() < 16) {
        uint8_t flags = data[pos];
        size_t len = ((size_t)data[pos + 1] << 8) | data[pos + 2];
        pos += 3;
        if (len > size - pos) len = size - pos;
        hostudp::Datagram d;
        d.data.assign(data + pos, data + pos + len);
        d.ip = (uint32_t)((flags & 1) ? kUpstream : kClient);
        d.port = (flags & 1) ? 53 : (uint16_t)(1024 + flags);
        hostudp::inbox.push_back(d);
        pos += len;
    }

    static const char *const domains[] = {"*", "", "www.Example.COM", "pico.local"};
    {
        DNSServer dns;
        dns.setTTL(300);
        if (dns.start(53, domains[cfg & 3], IPAddress(192, 168, 4, 1),
                      (cfg & 4) ? kUpstream : IPAddress((uint32_t)0))) {
            while (!hostudp::inbox.empty()) {
                dns.processNextRequest();
            }
        }
    }
    hostudp::reset();
    return 0;
}
