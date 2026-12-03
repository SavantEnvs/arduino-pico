// Fuzz the WebServer's HTTP request handling (libraries/WebServer/src/Parsing.cpp, HTTPServer.cpp):
// request line, headers, query and url-encoded form arguments, multipart/form-data uploads, raw
// bodies, Basic auth, URI matching (plain, {} braces, glob). The input is everything one TCP client
// sends; it reaches the parser through the public WebServerTemplate::handleClient(), with a fake
// WiFiServer/WiFiClient (mayhem/shim) standing in for lwIP. A fresh server is built per input.
#include <Arduino.h>
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <uri/UriGlob.h>

using HostWebServer = WebServerTemplate<WiFiServer, 80>;

// Accepts uploads and raw bodies for one URI and reads every field the library fills in.
class BodySink : public RequestHandler {
public:
    BodySink(const char *uri, HTTPMethod method) : _uri(uri), _method(method) {}
    bool canHandle(HTTPServer &, HTTPMethod method, String uri) override {
        return method == _method && uri == _uri;
    }
    bool canUpload(HTTPServer &, String uri) override { return uri == _uri; }
    bool canRaw(HTTPServer &, String uri) override { return uri == _uri; }
    bool handle(HTTPServer &server, HTTPMethod, String) override {
        server.send(200, "text/plain", String((unsigned long)_seen));
        return true;
    }
    void upload(HTTPServer &, String, HTTPUpload &up) override {
        _seen += up.currentSize + up.totalSize + up.filename.length() + up.name.length() + up.type.length() +
                 (up.currentSize ? up.buf[up.currentSize - 1] : 0);
    }
    void raw(HTTPServer &, String, HTTPRaw &r) override {
        _seen += r.currentSize + r.totalSize + (r.currentSize ? r.buf[r.currentSize - 1] : 0);
    }

private:
    String _uri;
    HTTPMethod _method;
    size_t _seen = 0;
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    hostnet::reset(data, size);
    {
        HostWebServer server(80);
        server.collectHeaders("Cookie", "User-Agent", "Content-Type");
        server.on("/", HTTP_GET, [&]() {
            String out = server.arg("q") + server.header("Cookie") + server.hostHeader();
            for (int i = 0; i < server.args(); i++) out += server.argName(i) + "=" + server.arg(i);
            server.send(200, "text/plain", out);
        });
        server.on("/login", [&]() {
            if (!server.authenticate("admin", "pico")) {
                server.requestAuthentication(BASIC_AUTH, "pico");
                return;
            }
            server.send(200, "text/plain", "ok");
        });
        server.on(UriBraces("/users/{}/posts/{}"), [&]() {
            server.send(200, "text/plain", server.pathArg(0) + "/" + server.pathArg(1));
        });
        server.on(UriGlob("/files/*.txt"), HTTP_ANY, [&]() { server.send(200, "text/plain", server.uri()); });
        // Bodies: upstream's FunctionRequestHandler calls the same ufn for multipart uploads AND raw
        // bodies, so inside a ufn server.upload()/server.raw() may be a null unique_ptr; that is the
        // library's contract, not a bug. The ufn below therefore only reads request-level state, and the
        // upload/raw objects are read through a RequestHandler (addHandler), which the library hands the
        // HTTPUpload&/HTTPRaw& it is filling.
        server.on("/form", HTTP_POST, [&]() { server.send(200, "text/plain", "done"); }, [&]() {
            volatile size_t n = server.uri().length() + server.args();
            (void)n;
        });
        server.addHandler(new BodySink("/upload", HTTP_POST));
        server.addHandler(new BodySink("/raw", HTTP_PUT));
        server.onNotFound([&]() { server.send(404, "text/plain", server.uri()); });
        server.begin();
        for (int i = 0; i < 8; i++) {
            server.handleClient();
        }
    }
    hostnet::reset(nullptr, 0);
    return 0;
}
