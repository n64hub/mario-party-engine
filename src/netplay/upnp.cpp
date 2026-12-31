// upnp.h says what this is.
#include "upnp.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace netplay {

namespace {

constexpr int kLease = 3600;                     // seconds a forward lasts unless renewed
constexpr auto kRenew = std::chrono::minutes(20);  // renewed this often

bool iequal_prefix(std::string_view s, std::string_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); i++) {
        char a = s[i], b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = char(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = char(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

// "http://host:port/path" into its parts; the port is 80 when not given.
bool split_url(const std::string& url, std::string& host, uint16_t& port, std::string& path) {
    if (!iequal_prefix(url, "http://")) return false;
    size_t start = 7, slash = url.find('/', start);
    std::string hostport = url.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    path = slash == std::string::npos ? "/" : url.substr(slash);
    size_t colon = hostport.rfind(':');
    port = 80;
    if (colon != std::string::npos) {
        int p = std::atoi(hostport.c_str() + colon + 1);
        if (p <= 0 || p > 65535) return false;
        port = uint16_t(p);
        hostport.resize(colon);
    }
    host = hostport;
    return !host.empty();
}

// "http://host:port" of a URL.
std::string url_base(const std::string& url) {
    size_t p = url.find("://");
    if (p == std::string::npos) return "";
    size_t e = url.find('/', p + 3);
    return url.substr(0, e);
}

// Text that goes into a request's head as it is (a URL's host and path, the service's name): the router's words, so
// nothing in it may end a line or a quoted value (no request of the router's own making, nothing else smuggled in).
bool head_safe(const std::string& s) {
    for (unsigned char c : s)
        if (c <= ' ' || c >= 0x7F || c == '"') return false;
    return true;
}

// A chunked body put back together.
std::string dechunk(const std::string& in) {
    std::string out;
    size_t at = 0;
    while (at < in.size()) {
        size_t eol = in.find("\r\n", at);
        if (eol == std::string::npos) break;
        size_t n = std::strtoul(in.c_str() + at, nullptr, 16);
        if (n == 0 || eol + 2 + n > in.size()) break;
        out.append(in, eol + 2, n);
        at = eol + 2 + n + 2;
    }
    return out;
}

}  // namespace

namespace upnp_detail {

bool xml_tag(const std::string& xml, const char* tag, std::string& out) {
    size_t tl = std::strlen(tag);
    for (size_t p = xml.find('<'); p != std::string::npos; p = xml.find('<', p + 1)) {
        size_t q = p + 1, e = q, colon = std::string::npos;
        while (e < xml.size() && xml[e] != '>' && xml[e] != ' ' && xml[e] != '/') {
            if (xml[e] == ':') colon = e;
            e++;
        }
        if (colon != std::string::npos) q = colon + 1;
        if (e - q != tl || e >= xml.size() || xml[e] == '/' || !iequal_prefix(std::string_view(xml).substr(q), tag))
            continue;
        size_t v = xml.find('>', e);
        if (v == std::string::npos) return false;
        size_t end = xml.find('<', ++v);
        if (end == std::string::npos) return false;
        out = xml.substr(v, end - v);
        size_t a = out.find_first_not_of(" \r\n\t"), b = out.find_last_not_of(" \r\n\t");
        out = a == std::string::npos ? "" : out.substr(a, b - a + 1);
        return true;
    }
    return false;
}

int http(const std::string& url, const char* method, const std::string& headers, const std::string& body,
         std::string& body_out, int timeout_ms) {
    body_out.clear();
    std::string host, path;
    uint16_t port;
    Addr to;
    if (!split_url(url, host, port, path) || !head_safe(host) || !head_safe(path) || !resolve(host.c_str(), port, to))
        return -1;
    int64_t deadline = now_ms() + timeout_ms;
    TcpStream s;
    if (!s.connect(to, timeout_ms)) return -1;
    std::string req = std::string(method) + " " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
                      "\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + headers +
                      "\r\n" + body;
    if (!s.send_all(req.data(), req.size())) return -1;
    std::string got;
    char buf[4096];
    size_t header_end = std::string::npos, want = std::string::npos;
    for (;;) {
        int left = int(deadline - now_ms());
        if (left <= 0) break;
        int n = s.recv(buf, sizeof buf, left);
        if (n <= 0) break;
        got.append(buf, size_t(n));
        if (got.size() > (1u << 20)) return -1;
        if (header_end == std::string::npos && (header_end = got.find("\r\n\r\n")) != std::string::npos) {
            for (size_t l = got.find("\r\n") + 2; l < header_end; l = got.find("\r\n", l) + 2) {
                if (iequal_prefix(std::string_view(got).substr(l), "content-length:"))
                    want = header_end + 4 + std::strtoul(got.c_str() + l + 15, nullptr, 10);
            }
        }
        if (want != std::string::npos && got.size() >= want) break;
    }
    if (header_end == std::string::npos || !iequal_prefix(got, "HTTP/1.")) return -1;
    int status = std::atoi(got.c_str() + 9);
    body_out = got.substr(header_end + 4, want == std::string::npos ? std::string::npos : want - header_end - 4);
    for (size_t l = got.find("\r\n") + 2; l < header_end; l = got.find("\r\n", l) + 2) {
        std::string_view line = std::string_view(got).substr(l, got.find("\r\n", l) - l);
        if (iequal_prefix(line, "transfer-encoding:") && line.find("chunked") != std::string_view::npos)
            body_out = dechunk(body_out);
    }
    return status > 0 ? status : -1;
}

bool is_private(uint32_t ip) { return private_ip(ip); }

}  // namespace upnp_detail

using namespace upnp_detail;

UpnpOptions upnp_options() {
    UpnpOptions o;
    const char* e = std::getenv("MPNET_UPNP_SSDP");
    Addr a;
    if (e && parse_addr(e, a)) o.search = a;
    return o;
}

bool upnp_enabled() {
    const char* e = std::getenv("MPNET_UPNP");
    return !(e && std::string(e) == "0");
}

struct PortForward::State {
    std::string control, service, router = "a router";
    uint32_t lan = 0, ext_ip = 0;
    uint16_t port = 0, ext = 0;
    int lease = kLease, http_ms = 2500;

    std::mutex m;
    std::condition_variable cv;
    bool quit = false;
    bool kept = false;  // keep(): not removed at the end

    // A SOAP call to the router's connection service: the HTTP status, the UPnP error code (718, ...) in err.
    int soap(const char* action, const std::string& args, std::string& out, int& err) const {
        std::string body =
            "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
            std::string(action) + " xmlns:u=\"" + service + "\">" + args + "</u:" + action +
            "></s:Body></s:Envelope>\r\n";
        std::string headers = "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + service + "#" + action +
                              "\"\r\n";
        int st = http(control, "POST", headers, body, out, http_ms);
        std::string e;
        err = st != 200 && xml_tag(out, "errorCode", e) ? std::atoi(e.c_str()) : 0;
        return st;
    }
    static std::string mapping_key(uint16_t ext) {
        return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(ext) +
               "</NewExternalPort><NewProtocol>UDP</NewProtocol>";
    }
    std::string lan_text() const {
        std::string s = to_string(Addr{lan, 0});
        return s.substr(0, s.rfind(':'));
    }
    bool add(uint16_t e, int& err) const {
        std::string out;
        return soap("AddPortMapping",
                    mapping_key(e) + "<NewInternalPort>" + std::to_string(port) + "</NewInternalPort><NewInternalClient>" +
                        lan_text() + "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>" +
                        kUpnpDescription + "</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(lease) +
                        "</NewLeaseDuration>",
                    out, err) == 200;
    }
    bool remove(uint16_t e) const {
        std::string out;
        int err;
        return soap("DeletePortMapping", mapping_key(e), out, err) == 200;
    }
    // Is the forward of `e` ours (to this PC, with our description)?
    bool is_ours(uint16_t e) const {
        std::string out, client, desc;
        int err;
        if (soap("GetSpecificPortMappingEntry", mapping_key(e), out, err) != 200) return false;
        xml_tag(out, "NewInternalClient", client);
        xml_tag(out, "NewPortMappingDescription", desc);
        return client == lan_text() && desc == kUpnpDescription;
    }

    // Is the URL on the device at `ip`? Every URL a router names must be on the router that answered the search, so
    // that whatever answers it can't send this PC's requests to another device (another router told to forward a port
    // to this PC, a service on this PC itself).
    static bool on(const std::string& url, uint32_t ip) {
        std::string host, path;
        uint16_t port;
        Addr a;
        return split_url(url, host, port, path) && head_safe(host) && resolve(host.c_str(), port, a) && a.ip == ip;
    }

    // The router's connection service, from its description file at `location` (the router at `ip` named it).
    bool try_location(const std::string& location, uint32_t ip) {
        std::string xml, base = url_base(location), v, name;
        if (!on(location, ip) || http(location, "GET", "", "", xml, http_ms) != 200) return false;
        if (xml_tag(xml, "URLBase", v) && !url_base(v).empty() && on(url_base(v), ip)) base = url_base(v);
        // the first WANIPConnection / WANPPPConnection service, and the controlURL inside its <service> block (of the
        // first 64 services: a router has a handful, and each one looked at copies its block)
        int services = 0;
        for (size_t p = xml.find("<serviceType>"); p != std::string::npos && services++ < 64;
             p = xml.find("<serviceType>", p + 1)) {
            size_t v0 = p + 13, end = xml.find("</serviceType>", v0), block_end = xml.find("</service>", v0);
            if (end == std::string::npos || block_end == std::string::npos || end > block_end) continue;
            std::string svc = xml.substr(v0, end - v0), ctrl;
            if (svc.find(":WANIPConnection:") == std::string::npos && svc.find(":WANPPPConnection:") == std::string::npos)
                continue;
            if (!xml_tag(xml.substr(v0, block_end - v0), "controlURL", ctrl)) continue;
            if (ctrl.empty() || !head_safe(svc)) continue;
            std::string url = iequal_prefix(ctrl, "http://") ? ctrl : base + (ctrl[0] == '/' ? "" : "/") + ctrl;
            if (!on(url, ip)) continue;
            control = url;
            service = svc;
            if (xml_tag(xml, "friendlyName", name) && !name.empty()) router = name;
            std::string host, path;
            uint16_t hport;
            Addr router_addr;
            if (!split_url(control, host, hport, path) || !resolve(host.c_str(), hport, router_addr)) return false;
            lan = local_ip_toward(router_addr);  // this PC's address on the router's side
            return lan != 0;
        }
        return false;
    }

    // Finds the router: 1 found, 0 none answered, -1 something answered but doesn't do forwards.
    int discover(const UpnpOptions& o) {
        static const char* const targets[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                                              "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                                              "urn:schemas-upnp-org:service:WANIPConnection:1"};
        UdpSocket s;
        if (!s.open(0)) return 0;
        std::vector<std::pair<std::string, uint32_t>> locations;  // each with the address that named it
        int64_t t0 = now_ms(), last_answer = 0;
        for (int round = 0; round < 2 && locations.empty(); round++) {
            for (const char* t : targets) {
                std::string m = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\n"
                                "ST: " + std::string(t) + "\r\n\r\n";
                s.send_to(o.search, m.data(), m.size());
            }
            int64_t until = round ? t0 + o.search_ms : t0 + o.search_ms * 2 / 5;
            while (now_ms() < until && locations.size() < 6) {
                char buf[1500];
                Addr from;
                int n = s.recv_from(buf, sizeof buf - 1, from, 100);
                if (n <= 0) {  // answers came and then stopped
                    if (!locations.empty() && now_ms() - t0 > 800 && now_ms() - last_answer > 200) break;
                    continue;
                }
                if (!from.ip || !is_private(from.ip)) continue;  // a router is on this side of the internet
                std::string answer(buf, size_t(n));
                for (size_t l = 0; l < answer.size();) {
                    size_t e = answer.find("\r\n", l);
                    if (e == std::string::npos) e = answer.size();
                    if (iequal_prefix(std::string_view(answer).substr(l), "location:")) {
                        std::string loc = answer.substr(l + 9, e - l - 9);
                        loc.erase(0, loc.find_first_not_of(' '));
                        bool seen = false;
                        for (auto& k : locations) seen |= k.first == loc;
                        if (!seen && loc.size() >= 8) locations.emplace_back(loc, from.ip);
                        last_answer = now_ms();
                    }
                    l = e + 2;
                }
            }
        }
        if (locations.empty()) return 0;
        for (auto& [loc, ip] : locations)
            if (try_location(loc, ip)) return 1;
        return -1;
    }

    // The router's internet address, 0 when it doesn't say.
    uint32_t internet_ip() const {
        std::string out, ip;
        int err;
        Addr a;
        if (soap("GetExternalIPAddress", "", out, err) == 200 && xml_tag(out, "NewExternalIPAddress", ip) &&
            parse_addr(ip + ":1", a))  // (a port is needed, and 0 is refused)
            return a.ip;
        return 0;
    }

    // Adds the forward: our port, else one of the next nine.
    bool open(std::string& why) {
        int err = 0;
        for (int i = 0; i < 10 && !ext; i++) {
            uint16_t p = uint16_t(port + i);
            if (p < port) break;  // past 65535
            if (add(p, err)) {
                ext = p;
            } else if (err == 725 && lease) {  // only forwards with no time limit
                lease = 0;
                i--;
            } else if (err == 718 && is_ours(p) && remove(p) && add(p, err)) {  // ours, left by a crash
                ext = p;
            } else if (err != 718) {  // 718: another PC has it, so the next port
                break;
            }
        }
        if (!ext) why = err ? "the router refused the forward (UPnP error " + std::to_string(err) + ")"
                            : "the router didn't answer the request to forward it";
        return ext != 0;
    }

    // Renews the forward until told to quit, then removes it.
    void run() {
        std::unique_lock<std::mutex> lock(m);
        while (!quit) {
            if (cv.wait_for(lock, kRenew, [this] { return quit; })) break;
            if (!lease) continue;  // a forward with no time limit needs no renewing
            lock.unlock();
            int err;
            add(ext, err);
            lock.lock();
        }
        bool leave_it = kept;
        lock.unlock();
        if (!leave_it) remove(ext);
    }
};

uint32_t router_internet_ip() {
    if (!upnp_enabled()) return 0;
    UpnpOptions o = upnp_options();
    o.search_ms = 1200;  // a room code opens and joins without it
    PortForward::State s;
    s.http_ms = 800;
    return s.discover(o) > 0 ? s.internet_ip() : 0;
}

std::unique_ptr<PortForward> PortForward::open(uint16_t port, std::string& why, const UpnpOptions& options) {
    auto s = std::make_shared<State>();
    s->port = port;
    s->http_ms = options.http_ms;
    int found = s->discover(options);
    if (found <= 0) {
        why = found ? "the router doesn't offer port forwarding (UPnP)"
                    : "no router answered (UPnP is off in it, or this network has none)";
        return nullptr;
    }
    s->ext_ip = s->internet_ip();
    if (!s->open(why)) return nullptr;
    std::thread([s] { s->run(); }).detach();
    return std::unique_ptr<PortForward>(new PortForward(s));
}

PortForward::PortForward(std::shared_ptr<State> s) : s_(std::move(s)) {}

PortForward::~PortForward() {
    std::lock_guard<std::mutex> lock(s_->m);
    s_->quit = true;
    s_->cv.notify_all();
}

void PortForward::keep() {
    std::lock_guard<std::mutex> lock(s_->m);
    s_->kept = true;
}

uint16_t PortForward::external_port() const { return s_->ext; }
uint32_t PortForward::external_ip() const { return s_->ext_ip; }
bool PortForward::behind_another_router() const { return s_->ext_ip && is_private(s_->ext_ip); }
const std::string& PortForward::router_name() const { return s_->router; }

}  // namespace netplay
