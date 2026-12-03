// Host stand-in for MD5Builder (libraries/MD5Builder is a wrapper over BearSSL's MD5, which this repo
// ships only as a prebuilt ARM library). Only HTTP digest authentication uses it in the WebServer;
// this returns a fixed digest, so digest credentials never match (Basic auth is unaffected).
#pragma once
#include <Arduino.h>

class MD5Builder {
public:
    void begin() {}
    void add(const uint8_t *, uint16_t) {}
    void add(const char *) {}
    void add(const String &) {}
    void calculate() {}
    void getBytes(uint8_t *out) { memset(out, 0, 16); }
    void getChars(char *out) { memset(out, '0', 32); out[32] = 0; }
    String toString() { return String("00000000000000000000000000000000"); }
};
