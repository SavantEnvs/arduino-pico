#!/usr/bin/env bash
# mayhem/build.sh — host (x86) fuzz build of arduino-pico's input-parsing libraries.
#
# Upstream only builds for the RP2040/RP2350 with arm-none-eabi-gcc (Arduino IDE / PlatformIO), so
# there is no host build to reuse. This compiles the library sources the targets fuzz, unchanged,
# for the host against mayhem/shim/ (a small Arduino.h + WiFiUDP/IPAddress/lwIP-byte-order stand-ins
# for the hardware and network stack) and the core's ArduinoCore-API (the submodule this repo pins,
# cached in the image under /opt/toolchains/deps because CI checkouts carry no submodule content),
# and the http_parser.h header the WebServer takes its HTTP method enum from (also a submodule).
#   fatfs_image  libraries/FatFS/src/ff.cpp + ffunicode.cpp   FAT image -> mount, walk, read, write
#   dnsserver    libraries/DNSServer/src/DNSServer.cpp        DNS datagrams -> processNextRequest()
#   webserver    libraries/WebServer/src/Parsing.cpp + HTTPServer.cpp  HTTP request -> handleClient()
#   core_string  ArduinoCore-API String.cpp / Stream.cpp      text -> String ops, Stream parsers
# Also builds mayhem/tests/selftest (normal flags) which mayhem/test.sh runs.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${ARDUINO_API:=/opt/toolchains/deps/ArduinoCore-API-82928635/src}"
: "${HTTP_PARSER:=/opt/toolchains/deps/http-parser-ec8b5ee6/src}"

cd "$SRC"
M="$SRC/mayhem"
OUT="$M/out"          # objects (gitignored via mayhem/.gitignore)
mkdir -p "$OUT/fuzz" "$OUT/test"

# mayhem/shim comes first so its Arduino.h/WiFi*.h win over the RP2040 core's.
INC=(-I"$M/shim" -I"$ARDUINO_API" -I"$ARDUINO_API/api" -I"$ARDUINO_API/api/deprecated-avr-comp"
     -I"$HTTP_PARSER" -I"$SRC/libraries/FatFS/src" -I"$SRC/libraries/DNSServer/src"
     -I"$SRC/libraries/WebServer/src" -I"$SRC/cores/rp2040")
CORE_SRCS=("$ARDUINO_API/api/String.cpp" "$ARDUINO_API/api/Print.cpp" "$ARDUINO_API/api/Stream.cpp"
           "$ARDUINO_API/test/src/itoa.cpp" "$ARDUINO_API/test/src/dtostrf.cpp" "$M/shim/hostcore.cpp")
FAT_SRCS=("$SRC/libraries/FatFS/src/ff.cpp" "$SRC/libraries/FatFS/src/ffunicode.cpp" "$M/shim/ramdisk.cpp")
DNS_SRCS=("$SRC/libraries/DNSServer/src/DNSServer.cpp")
WEB_SRCS=("$SRC/libraries/WebServer/src/Parsing.cpp" "$SRC/libraries/WebServer/src/HTTPServer.cpp"
          "$SRC/libraries/WebServer/src/detail/mimetable.cpp" "$SRC/cores/rp2040/libb64/cencode.cpp"
          "$SRC/cores/rp2040/FS.cpp")

# compile <outdir> <flags...> -- <sources...>: one object per source, named after its path; the
# object paths are left in OBJS.
compile() {
    local dir=$1; shift
    local flags=()
    while [ "$1" != "--" ]; do flags+=("$1"); shift; done; shift
    OBJS=()
    local s o
    for s in "$@"; do
        o="$dir/$(echo "${s#/}" | tr '/' '_').o"
        $CXX -std=gnu++17 -DHOST "${flags[@]}" "${INC[@]}" -c "$s" -o "$o"
        OBJS+=("$o")
    done
}

# 1) Fuzz build: project sources and harnesses with the sanitizers and DWARF 3.
FZ=($SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link)
compile "$OUT/fuzz" "${FZ[@]}" -- "${CORE_SRCS[@]}"; CORE_O=("${OBJS[@]}")
compile "$OUT/fuzz" "${FZ[@]}" -- "${FAT_SRCS[@]}"; FAT_O=("${OBJS[@]}")
compile "$OUT/fuzz" "${FZ[@]}" -- "${DNS_SRCS[@]}"; DNS_O=("${OBJS[@]}")
# WebServer: HTTP_ANY is defined upstream as (HTTPMethod)255, outside the http_method enum, and every
# handler registration and request match loads it, so UBSan's `enum` check would abort every input
# before any parsing. Only that one check is relaxed, and only for the WebServer code + its harness.
FZ_WEB=("${FZ[@]}" -fno-sanitize=enum)
compile "$OUT/fuzz" "${FZ_WEB[@]}" -- "${WEB_SRCS[@]}"; WEB_O=("${OBJS[@]}")
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$OUT/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"

link_target() {   # name harness objs...  (harness compile flags: the HFLAGS array)
    local name=$1 harness=$2; shift 2
    local h
    compile "$OUT/fuzz" "${HFLAGS[@]}" -- "$harness"; h=("${OBJS[@]}")
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "${h[@]}" "$@" "$OUT/fuzz/lsan_off.o" -lm \
        -o "$SRC/$name"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/fuzz/standalone_main.o" "${h[@]}" "$@" "$OUT/fuzz/lsan_off.o" -lm \
        -o "$SRC/$name-standalone"
}
HFLAGS=("${FZ[@]}")
link_target fuzz_fatfs_image "$M/fatfs_image/fuzz_fatfs_image.cpp" "${FAT_O[@]}"
link_target fuzz_dnsserver "$M/dnsserver/fuzz_dnsserver.cpp" "${DNS_O[@]}" "${CORE_O[@]}"
HFLAGS=("${FZ_WEB[@]}")
link_target fuzz_webserver "$M/webserver/fuzz_webserver.cpp" "${WEB_O[@]}" "${CORE_O[@]}"
HFLAGS=("${FZ[@]}")
link_target fuzz_core_string "$M/core_string/fuzz_core_string.cpp" "${CORE_O[@]}"

# 2) Test build: the same sources with normal flags, for mayhem/test.sh.
TF=(-O1 $COVERAGE_FLAGS)
compile "$OUT/test" "${TF[@]}" -- "${CORE_SRCS[@]}" "${FAT_SRCS[@]}" "${DNS_SRCS[@]}" \
    "${WEB_SRCS[@]}" "$M/tests/selftest.cpp"; T_O=("${OBJS[@]}")
$CXX $COVERAGE_FLAGS "${T_O[@]}" -lm -o "$OUT/selftest"
echo "build.sh: done"
