// Host shim for <Arduino.h>: the parts of the Arduino core API the fuzzed libraries use, without the
// RP2040 hardware headers. String/Print/Stream are the real ArduinoCore-API sources (the
// ArduinoCore-API submodule at the commit this repo pins, cached under /opt/toolchains/deps).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "api/Common.h"
#ifdef __cplusplus
#include "api/String.h"
#include "api/Print.h"
#include "api/Stream.h"
#include "IPAddress.h"
using namespace arduino;

#ifndef FPSTR
#define FPSTR(p) ((const __FlashStringHelper *)(p))
#endif
#define DEBUGV(...) do { } while (0)

// rp2040 object: only getCycleCount() is used (to seed srand). Constant so runs are deterministic.
class HostRP2040 {
public:
    uint32_t getCycleCount() { return 0; }
    unsigned long hwrand32() { return (unsigned long)(rand() & 0xffffffffu); }  // digest-auth nonce
};
extern HostRP2040 rp2040;

long random(long howbig);
long random(long howsmall, long howbig);
#endif
