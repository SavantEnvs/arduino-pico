// Fuzz the core's text parsing used on network data by every library here (WebServer, HTTPClient,
// ArduinoOTA): arduino::String operations and the Stream parsers parseInt/parseFloat/find/
// readStringUntil/readBytesUntil, from the ArduinoCore-API sources the core is built with.
// Input: byte 0 = delimiter char, byte 1 = a split point; the rest is the text.
#include <Arduino.h>

namespace {
class BufStream : public Stream {
public:
    BufStream(const uint8_t *d, size_t n) : _d(d), _n(n), _p(0) { setTimeout(1); }
    int available() override { return (int)(_n - _p); }
    int read() override { return _p < _n ? _d[_p++] : -1; }
    int peek() override { return _p < _n ? _d[_p] : -1; }
    size_t write(uint8_t) override { return 1; }
private:
    const uint8_t *_d;
    size_t _n, _p;
};
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return -1;
    char delim = (char)data[0];
    size_t split = data[1];
    const uint8_t *text = data + 2;
    size_t n = size - 2;

    String s;
    s.concat((const char *)text, (unsigned int)n);
    String t = s;
    t.trim();
    t.toLowerCase();
    t.toUpperCase();
    volatile long iv = s.toInt();
    volatile float fv = s.toFloat();
    volatile double dv = s.toDouble();
    (void)iv; (void)fv; (void)dv;
    int i = s.indexOf(delim);
    int j = s.lastIndexOf(delim);
    String a = s.substring(i < 0 ? 0 : i, j < 0 ? s.length() : j);
    String head = s.substring(0, split);
    String tail = s.substring(split);
    s.replace(head, tail);
    s.replace(delim, '_');
    s.startsWith(head);
    s.endsWith(tail);
    s.equalsIgnoreCase(a);
    a.remove(0, split);
    String num(s.toInt(), HEX);
    num += String(s.toDouble(), 3);

    BufStream st(text, n);
    st.parseInt();
    st.parseFloat(SKIP_WHITESPACE, delim);
    char tok[2] = {delim, 0};
    st.find(tok);
    st.findUntil((char *)"\r\n", tok);
    String line = st.readStringUntil(delim);
    char buf[32];
    st.readBytesUntil('\n', buf, sizeof(buf));
    st.parseInt(SKIP_ALL, delim);
    String rest = st.readString();
    return 0;
}
