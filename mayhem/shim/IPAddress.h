// Host stand-in for the core's IPAddress (upstream's is a wrapper around lwIP's ip_addr_t, and lwIP is
// not part of this build). IPv4 only: the fuzzed libraries here only use v4 addresses.
#pragma once
#include <stdint.h>
#include "api/String.h"

namespace arduino {
class IPAddress {
public:
    IPAddress() : _a(0) {}
    IPAddress(uint32_t a) : _a(a) {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
        : _a((uint32_t)a | ((uint32_t)b << 8) | ((uint32_t)c << 16) | ((uint32_t)d << 24)) {}
    operator uint32_t() const { return _a; }
    bool isSet() const { return _a != 0; }
    uint8_t operator[](int i) const { return (uint8_t)(_a >> (8 * i)); }
    bool operator==(const IPAddress &o) const { return _a == o._a; }
    bool operator!=(const IPAddress &o) const { return _a != o._a; }
    String toString() const {
        char b[16];
        snprintf(b, sizeof(b), "%u.%u.%u.%u", (*this)[0], (*this)[1], (*this)[2], (*this)[3]);
        return String(b);
    }
private:
    uint32_t _a;
};
}
