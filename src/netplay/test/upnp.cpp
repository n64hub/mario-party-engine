// UPnP (upnp.h) against a stand-in home router on 127.0.0.1: it answers the SSDP search with its description file's
// address, serves that file over HTTP, and takes SOAP calls (GetExternalIPAddress, AddPortMapping, DeletePortMapping,
// GetSpecificPortMappingEntry) with a real router's error codes, as drwienerful's tools/fake_igd.py did. Checks:
//   open       the forward: UDP, the port, to this PC, our description, an hour; removed when the PortForward goes
//   taken      a port another PC has (718): the next one
//   permanent  a router that keeps only forwards with no time limit (725): one with none
//   behind     a router whose internet address is a home one: said
//   ours       a forward of ours already there (a crashed game's) is replaced, not skipped
//   none       nobody answers the search, or something does that doesn't forward: null, and why
//   elsewhere  a router whose description sends this PC's requests to another address, or writes into a request's
//              head (a line of its own, a header): nothing is asked of anyone
//   parts      the XML and chunked-HTTP reading
//
// Run with no arguments for all of them, or name some. Exit code 0 when all pass.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "../upnp.h"

using namespace netplay;

namespace {

int failures = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            std::printf("  FAILED: %s: ", #cond);           \
            std::printf(__VA_ARGS__);                       \
            std::printf("\n");                              \
            failures++;                                     \
        }                                                   \
    } while (0)

const char* kSvc = "urn:schemas-upnp-org:service:WANIPConnection:1";

struct Forward {
    std::string client;
    int port = 0;
    std::string desc;
    int lease = 0;
};

// The stand-in router.
class FakeRouter {
public:
    std::string ext_ip = "203.0.113.7";
    bool permanent_only = false;
    bool no_forwarding = false;  // its description has no WANIPConnection service
    bool chunked = false;        // answers in chunks
    std::string control = "ctl/IPConn";  // its description's controlURL
    std::string service = kSvc;          // and the connection service's serviceType

    std::mutex m;
    std::map<int, Forward> forwards;
    std::set<std::string> actions;

    FakeRouter() {
        ssdp_.open(0);
        http_.open(0);
        thread_ = std::thread([this] { serve(); });
    }
    ~FakeRouter() {
        stop_ = true;
        thread_.join();
    }
    UpnpOptions options() const {
        UpnpOptions o;
        o.search = Addr{0x7F000001u, ssdp_.local_addr().port};
        o.search_ms = 1500;
        return o;
    }
    bool has(int port) {
        std::lock_guard<std::mutex> lock(m);
        return forwards.count(port) != 0;
    }
    Forward get(int port) {
        std::lock_guard<std::mutex> lock(m);
        return forwards[port];
    }
    uint16_t http_port() const { return http_.port(); }
    // Waits up to 3 s for the forward on `port` to be gone.
    bool gone(int port) {
        for (int i = 0; i < 300 && has(port); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return !has(port);
    }

private:
    UdpSocket ssdp_;
    TcpListener http_;
    std::thread thread_;
    std::atomic<bool> stop_{false};

    static std::string arg(const std::string& body, const char* name) {
        std::string v;
        upnp_detail::xml_tag(body, name, v);
        return v;
    }
    static std::string envelope(const std::string& inner) {
        return "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body>" +
               inner + "</s:Body></s:Envelope>";
    }
    static std::string ok(const std::string& action, const std::string& inner = "") {
        return envelope("<u:" + action + "Response xmlns:u=\"" + kSvc + "\">" + inner + "</u:" + action + "Response>");
    }
    static std::string fault(int code) {
        return envelope("<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail><UPnPError "
                        "xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>" +
                        std::to_string(code) + "</errorCode></UPnPError></detail></s:Fault>");
    }

    std::string description() const {
        std::string svc = no_forwarding ? "urn:schemas-upnp-org:service:Layer3Forwarding:1" : service;
        return "<?xml version=\"1.0\"?>\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\"><device><deviceType>"
               "urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><friendlyName>Pretend Router"
               "</friendlyName><deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType>"
               "<deviceList><device><serviceList>\n<service><serviceType>"
               "urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType><controlURL>/wancic</controlURL>"
               "</service>\n<service><serviceType>" +
               svc + "</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>" + control +
               "</controlURL></service>\n</serviceList></device></deviceList></device></deviceList></device>"
                     "</root>";
    }

    // One SOAP call: the status and the body.
    int soap(const std::string& action, const std::string& body, std::string& out) {
        std::lock_guard<std::mutex> lock(m);
        actions.insert(action);
        int p = std::atoi(arg(body, "NewExternalPort").c_str());
        if (action == "GetExternalIPAddress") {
            out = ok(action, "<NewExternalIPAddress>" + ext_ip + "</NewExternalIPAddress>");
        } else if (action == "AddPortMapping") {
            int lease = std::atoi(arg(body, "NewLeaseDuration").c_str());
            std::string client = arg(body, "NewInternalClient");
            if (arg(body, "NewProtocol") != "UDP") out = fault(402);
            else if (permanent_only && lease) out = fault(725);
            else if (forwards.count(p) && forwards[p].client != client) out = fault(718);
            else {
                forwards[p] = Forward{client, std::atoi(arg(body, "NewInternalPort").c_str()),
                                      arg(body, "NewPortMappingDescription"), lease};
                out = ok(action);
            }
        } else if (action == "DeletePortMapping") {
            if (forwards.erase(p)) out = ok(action);
            else out = fault(714);
        } else if (action == "GetSpecificPortMappingEntry") {
            auto it = forwards.find(p);
            if (it == forwards.end()) out = fault(714);
            else
                out = ok(action, "<NewInternalPort>" + std::to_string(it->second.port) + "</NewInternalPort>"
                                 "<NewInternalClient>" + it->second.client + "</NewInternalClient><NewEnabled>1"
                                 "</NewEnabled><NewPortMappingDescription>" + it->second.desc +
                                 "</NewPortMappingDescription><NewLeaseDuration>" +
                                 std::to_string(it->second.lease) + "</NewLeaseDuration>");
        } else {
            out = fault(401);
        }
        return out.find("<s:Fault>") == std::string::npos ? 200 : 500;
    }

    void answer(TcpStream& c) {
        std::string req;
        char buf[4096];
        size_t header_end = std::string::npos, want = std::string::npos;
        while (want == std::string::npos || req.size() < want) {
            int n = c.recv(buf, sizeof buf, 2000);
            if (n <= 0) return;
            req.append(buf, size_t(n));
            if (header_end == std::string::npos && (header_end = req.find("\r\n\r\n")) != std::string::npos) {
                size_t cl = req.find("Content-Length: ");
                want = header_end + 4 + (cl < header_end ? std::strtoul(req.c_str() + cl + 16, nullptr, 10) : 0);
            }
        }
        std::string body = req.substr(header_end + 4), out;
        int status = 404;
        if (req.rfind("GET /desc.xml ", 0) == 0) {
            status = 200;
            out = description();
        } else if (req.rfind("POST /ctl/IPConn ", 0) == 0) {
            size_t a = req.find("SOAPAction: \"");
            size_t hash = req.find('#', a), end = req.find('"', hash);
            status = soap(req.substr(hash + 1, end - hash - 1), body, out);
        }
        std::string reply = "HTTP/1.1 " + std::to_string(status) + (status == 200 ? " OK" : " Error") +
                            "\r\nContent-Type: text/xml\r\nConnection: close\r\n";
        if (chunked) {  // in pieces of 100
            reply += "Transfer-Encoding: chunked\r\n\r\n";
            for (size_t at = 0; at < out.size(); at += 100) {
                std::string piece = out.substr(at, 100);
                char len[16];
                std::snprintf(len, sizeof len, "%zx\r\n", piece.size());
                reply += len + piece + "\r\n";
            }
            reply += "0\r\n\r\n";
        } else {
            reply += "Content-Length: " + std::to_string(out.size()) + "\r\n\r\n" + out;
        }
        c.send_all(reply.data(), reply.size());
    }

    void serve() {
        while (!stop_) {
            char buf[1500];
            Addr from;
            int n = ssdp_.recv_from(buf, sizeof buf - 1, from, 10);
            if (n > 0 && std::string(buf, size_t(n)).rfind("M-SEARCH", 0) == 0) {
                std::string r = "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: "
                                "urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nEXT:\r\nLOCATION: "
                                "http://127.0.0.1:" + std::to_string(http_.port()) + "/desc.xml\r\n\r\n";
                ssdp_.send_to(from, r.data(), r.size());
            }
            TcpStream c;
            if (http_.accept(c, 10)) answer(c);
        }
    }
};

void test_open() {
    FakeRouter r;
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f != nullptr, "why: %s", why.c_str());
    if (!f) return;
    CHECK(f->external_port() == 17100, "%u", f->external_port());
    CHECK(f->external_ip() == 0xCB007107u, "%08x", f->external_ip());
    CHECK(!f->behind_another_router(), "203.0.113.7 is on the internet");
    CHECK(f->router_name() == "Pretend Router", "%s", f->router_name().c_str());
    Forward fw = r.get(17100);
    CHECK(fw.client == "127.0.0.1", "%s", fw.client.c_str());
    CHECK(fw.port == 17100, "%d", fw.port);
    CHECK(fw.desc == kUpnpDescription, "%s", fw.desc.c_str());
    CHECK(fw.lease == 3600, "%d", fw.lease);
    f.reset();
    CHECK(r.gone(17100), "the forward is still there after the PortForward went");
}

void test_taken() {
    FakeRouter r;
    r.forwards[17100] = Forward{"192.168.1.99", 17100, "someone else", 0};
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f && f->external_port() == 17101, "why: %s", why.c_str());
    CHECK(r.get(17101).port == 17100, "the next port goes to the room's own port");
    CHECK(r.get(17100).client == "192.168.1.99", "the other PC's forward is left alone");
    f.reset();
    CHECK(r.gone(17101), "removed");
    CHECK(r.has(17100), "the other PC's forward is still there");
}

void test_permanent() {
    FakeRouter r;
    r.permanent_only = true;
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f != nullptr, "why: %s", why.c_str());
    CHECK(r.get(17100).lease == 0, "%d", r.get(17100).lease);
    f.reset();
    CHECK(r.gone(17100), "removed");
}

void test_behind() {
    FakeRouter r;
    r.ext_ip = "100.72.1.2";  // the internet company's shared address (CGNAT)
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f && f->behind_another_router(), "why: %s", why.c_str());
}

void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

// The router asked for its internet address alone (a room code's gather): nothing is opened on it.
void test_address() {
    FakeRouter r;
    r.ext_ip = "100.72.1.2";
    const Addr at = r.options().search;
    set_env("MPNET_UPNP_SSDP", to_string(at).c_str());
    CHECK(router_internet_ip() == 0x64480102u, "%08x", router_internet_ip());
    {
        std::lock_guard<std::mutex> lock(r.m);
        CHECK(r.forwards.empty(), "%zu forwards", r.forwards.size());
    }
    set_env("MPNET_UPNP", "0");
    CHECK(router_internet_ip() == 0, "asked with UPnP off");
    set_env("MPNET_UPNP", "");
    set_env("MPNET_UPNP_SSDP", "");
}

void test_ours() {
    FakeRouter r;
    r.forwards[17100] = Forward{"127.0.0.1", 17100, kUpnpDescription, 3600};  // a crashed game's
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f && f->external_port() == 17100, "why: %s", why.c_str());
}

void test_none() {
    std::string why;
    UpnpOptions o;
    UdpSocket nobody;  // a port where no one answers
    nobody.open(0);
    o.search = Addr{0x7F000001u, nobody.local_addr().port};
    o.search_ms = 500;
    int64_t t0 = now_ms();
    auto f = PortForward::open(17100, why, o);
    CHECK(!f, "a forward with no router");
    CHECK(why.find("no router answered") == 0, "%s", why.c_str());
    CHECK(now_ms() - t0 < 1500, "took %lld ms", (long long)(now_ms() - t0));

    FakeRouter r;
    r.no_forwarding = true;
    f = PortForward::open(17100, why, r.options());
    CHECK(!f, "a forward from a router without the service");
    CHECK(why.find("doesn't offer port forwarding") != std::string::npos, "%s", why.c_str());
}

void test_elsewhere() {
    // {controlURL, what follows the service's type}; @ is the router's HTTP port
    const char* tries[][2] = {
        {"http://127.0.0.2:@/ctl/IPConn", ""},                                   // another address (the same server)
        {"ctl/IPConn HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Smuggled: 1", ""},       // a request line of its own
        {"ctl/IPConn", "\"\r\nX-Smuggled: \"urn:x:WANIPConnection:1"},          // a header in the SOAPAction
    };
    for (auto& t : tries) {
        FakeRouter r;
        r.control = t[0];
        size_t at = r.control.find('@');
        if (at != std::string::npos) r.control.replace(at, 1, std::to_string(r.http_port()));
        r.service = std::string(kSvc) + t[1];
        std::string why;
        auto f = PortForward::open(17100, why, r.options());
        CHECK(!f, "a forward through %s", t[0]);
        std::lock_guard<std::mutex> lock(r.m);
        CHECK(r.actions.empty(), "the router was asked something (%zu actions) through %s", r.actions.size(), t[0]);
    }
}

void test_parts() {
    std::string v;
    CHECK(upnp_detail::xml_tag("<a><s:Body><u:X><NewExternalIPAddress> 1.2.3.4\r\n</NewExternalIPAddress>",
                               "NewExternalIPAddress", v) && v == "1.2.3.4",
          "%s", v.c_str());
    CHECK(!upnp_detail::xml_tag("<NewExternalIPAddressX>1</NewExternalIPAddressX>", "NewExternalIPAddress", v),
          "a longer tag is another tag");
    CHECK(upnp_detail::xml_tag("<errorcode>718</errorcode>", "errorCode", v) && v == "718", "any case");
    CHECK(upnp_detail::is_private(0x0A000002u) && upnp_detail::is_private(0xC0A80101u) &&
              upnp_detail::is_private(0x64400001u) && !upnp_detail::is_private(0xCB007107u),
          "home and shared addresses");
    FakeRouter r;  // the whole forward over chunked answers
    r.chunked = true;
    std::string why;
    auto f = PortForward::open(17100, why, r.options());
    CHECK(f && f->external_ip() == 0xCB007107u, "chunked: %s", why.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    struct Test {
        const char* name;
        void (*run)();
    } tests[] = {{"open", test_open}, {"taken", test_taken}, {"permanent", test_permanent}, {"behind", test_behind},
                 {"address", test_address},
                 {"ours", test_ours}, {"none", test_none},   {"elsewhere", test_elsewhere}, {"parts", test_parts}};
    for (auto& t : tests) {
        bool want = argc == 1;
        for (int i = 1; i < argc; i++) want |= !std::strcmp(argv[i], t.name);
        if (!want) continue;
        int before = failures;
        t.run();
        std::printf("%s: %s\n", t.name, failures == before ? "ok" : "FAILED");
    }
    return failures ? 1 : 0;
}
