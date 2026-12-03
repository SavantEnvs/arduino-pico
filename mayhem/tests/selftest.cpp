// Known-answer tests for the code the fuzz targets cover, built with normal flags (no sanitizers).
// Prints "PASS <name>" / "FAIL <name>"; mayhem/test.sh counts them.
#include <Arduino.h>
#include <DNSServer.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <stdio.h>
#include <vector>
#include "ff.h"
#include "ramdisk.h"

using namespace fatfs;

static int failures = 0;
static void check(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}

static std::vector<uint8_t> dnsQuery(uint16_t id, const char *name, uint16_t qtype) {
    std::vector<uint8_t> q = {(uint8_t)(id >> 8), (uint8_t)id, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0};
    const char *p = name;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t len = dot ? (size_t)(dot - p) : strlen(p);
        q.push_back((uint8_t)len);
        q.insert(q.end(), p, p + len);
        p += len;
        if (*p == '.') p++;
    }
    q.push_back(0);
    q.push_back(qtype >> 8); q.push_back(qtype & 0xff);
    q.push_back(0); q.push_back(1);
    return q;
}

static void testDns() {
    // Captive portal: every A query is answered with the AP address.
    hostudp::reset();
    {
        DNSServer dns;
        dns.start(53, "*", IPAddress(192, 168, 4, 1));
        hostudp::inbox.push_back({dnsQuery(0x1234, "www.example.com", 1), (uint32_t)IPAddress(10, 0, 0, 7), 5555});
        dns.processNextRequest();
    }
    bool ok = hostudp::sent.size() == 1;
    if (ok) {
        const std::vector<uint8_t> &r = hostudp::sent[0].data;
        size_t n = r.size();
        ok = n == 12 + 21 + 16 && r[0] == 0x12 && r[1] == 0x34 && (r[2] & 0x80) &&
             r[7] == 1 && r[n - 4] == 192 && r[n - 3] == 168 && r[n - 2] == 4 && r[n - 1] == 1 &&
             r[n - 10] == 0 && r[n - 9] == 0 && r[n - 8] == 0 && r[n - 7] == 60 && r[n - 5] == 4 &&
             hostudp::sent[0].port == 5555;
    }
    check("dns_captive_answer", ok);

    // Named domain: www. prefix and case are ignored; other names get NXDOMAIN.
    hostudp::reset();
    {
        DNSServer dns;
        dns.start(53, "www.Pico.Local", IPAddress(10, 1, 2, 3));
        hostudp::inbox.push_back({dnsQuery(7, "PICO.local", 1), (uint32_t)IPAddress(10, 0, 0, 7), 4000});
        hostudp::inbox.push_back({dnsQuery(8, "other.org", 1), (uint32_t)IPAddress(10, 0, 0, 7), 4000});
        hostudp::inbox.push_back({dnsQuery(9, "pico.local", 28), (uint32_t)IPAddress(10, 0, 0, 7), 4000});
        dns.processNextRequest();
        dns.processNextRequest();
        dns.processNextRequest();
    }
    ok = hostudp::sent.size() == 3;
    if (ok) {
        const std::vector<uint8_t> &a = hostudp::sent[0].data, &b = hostudp::sent[1].data,
                                   &c = hostudp::sent[2].data;
        ok = a.size() > 4 && a[a.size() - 4] == 10 && a[a.size() - 1] == 3 && (a[3] & 0x0f) == 0 &&
             (b[3] & 0x0f) == 3 && b[7] == 0 && (c[3] & 0x0f) == 3;
    }
    check("dns_named_domain", ok);

    // Short packets are dropped without a reply.
    hostudp::reset();
    {
        DNSServer dns;
        dns.start(53, "*", IPAddress(192, 168, 4, 1));
        hostudp::inbox.push_back({{1, 2, 3}, (uint32_t)IPAddress(10, 0, 0, 7), 4000});
        dns.processNextRequest();
    }
    check("dns_short_dropped", hostudp::sent.empty());
}

static void testFat() {
    static uint8_t disk[512 * 512];
    memset(disk, 0, sizeof(disk));
    ramdisk_data = disk;
    ramdisk_size = sizeof(disk);
    static BYTE work[FF_MAX_SS];
    MKFS_PARM opt = {FM_FAT, 0, 0, 0, 0};
    check("fat_mkfs", f_mkfs("", &opt, work, sizeof(work)) == FR_OK && disk[510] == 0x55 && disk[511] == 0xAA);
    FATFS fs;
    bool ok = f_mount(&fs, "", 1) == FR_OK;
    FIL fp;
    UINT bw = 0, br = 0;
    ok = ok && f_mkdir("/DATA") == FR_OK;
    ok = ok && f_open(&fp, "/DATA/Hello World.txt", FA_WRITE | FA_CREATE_NEW) == FR_OK;
    ok = ok && f_write(&fp, "hello, fat", 10, &bw) == FR_OK && bw == 10 && f_close(&fp) == FR_OK;
    char buf[32] = {0};
    ok = ok && f_open(&fp, "/data/HELLO WORLD.TXT", FA_READ) == FR_OK;
    ok = ok && f_read(&fp, buf, sizeof(buf), &br) == FR_OK && br == 10 && memcmp(buf, "hello, fat", 10) == 0;
    f_close(&fp);
    check("fat_write_read_lfn", ok);
    DIR dir;
    FILINFO fno;
    ok = f_opendir(&dir, "/DATA") == FR_OK && f_readdir(&dir, &fno) == FR_OK &&
         strcmp(fno.fname, "Hello World.txt") == 0 && fno.fsize == 10;
    f_closedir(&dir);
    check("fat_readdir", ok);
    f_mount(nullptr, "", 0);
    memset(disk, 0xff, 512);
    check("fat_reject_garbage", f_mount(&fs, "", 1) == FR_NO_FILESYSTEM);
    ramdisk_data = nullptr;
}

namespace {
class BufStream : public Stream {
public:
    BufStream(const char *s) : _s(s), _p(0) { setTimeout(1); }
    int available() override { return (int)(strlen(_s) - _p); }
    int read() override { return _s[_p] ? _s[_p++] : -1; }
    int peek() override { return _s[_p] ? _s[_p] : -1; }
    size_t write(uint8_t) override { return 1; }
private:
    const char *_s;
    size_t _p;
};
}

static void testString() {
    String s("  Content-Length: 42 \r\n");
    s.trim();
    check("string_trim_toint", s == "Content-Length: 42" && s.substring(16).toInt() == 42 && s.indexOf(':') == 14);
    String u("a+b%20c");
    u.replace("%20", " ");
    u.replace('+', ' ');
    check("string_replace", u == "a b c" && u.length() == 5);
    BufStream st("x=-123&y=4.5;rest");
    long v = st.parseInt();
    float f = st.parseFloat();
    String r = st.readStringUntil(';');
    String rest = st.readString();
    check("stream_parse", v == -123 && f > 4.49f && f < 4.51f && r == "" && rest == "rest");
}

static std::string httpExchange(const char *req) {
    hostnet::reset((const uint8_t *)req, strlen(req));
    {
        WebServerTemplate<WiFiServer, 80> server(80);
        server.on("/", HTTP_GET, [&]() { server.send(200, "text/plain", "q=" + server.arg("q") + ";n=" + String(server.args())); });
        server.on(UriBraces("/users/{}"), [&]() { server.send(200, "text/plain", "user " + server.pathArg(0)); });
        server.on("/form", HTTP_POST, [&]() { server.send(200, "text/plain", server.arg("name") + "|" + server.arg("msg")); });
        server.onNotFound([&]() { server.send(404, "text/plain", "nf " + server.uri()); });
        server.begin();
        for (int i = 0; i < 4; i++) server.handleClient();
    }
    return hostnet::tx;
}

static bool has(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

static void testWeb() {
    std::string r = httpExchange("GET /?q=hello%20world&x=1 HTTP/1.1\r\nHost: pico\r\n\r\n");
    check("web_get_args", has(r, "HTTP/1.1 200 OK") && has(r, "q=hello world;n=2") && has(r, "Content-Length: 17"));
    r = httpExchange("GET /users/42 HTTP/1.1\r\nHost: pico\r\n\r\n");
    check("web_uri_braces", has(r, "HTTP/1.1 200") && has(r, "user 42"));
    r = httpExchange("GET /missing HTTP/1.1\r\n\r\n");
    check("web_not_found", has(r, "HTTP/1.1 404") && has(r, "nf /missing"));
    r = httpExchange("POST /form HTTP/1.1\r\nContent-Type: application/x-www-form-urlencoded\r\n"
                     "Content-Length: 20\r\n\r\nname=pi+co&msg=a%26b");
    check("web_post_form", has(r, "HTTP/1.1 200") && has(r, "pi co|a&b"));
}

int main() {
    testWeb();
    testDns();
    testFat();
    testString();
    return failures ? 1 : 0;
}
