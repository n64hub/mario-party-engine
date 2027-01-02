// webrtc.h says what this is.
#ifdef __EMSCRIPTEN__

#include "webrtc.h"

#include <emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace netplay {

namespace {

struct Datagram {
    Addr from;
    std::vector<uint8_t> bytes;
};

// One room socket: what has come in on its channels, read by recv_from.
struct Hub {
    std::mutex m;
    std::condition_variable cv;
    std::deque<Datagram> in;
};

std::mutex g_m;  // the two maps and the counters
std::map<intptr_t, std::shared_ptr<Hub>> g_hubs;  // a socket's handle -> its hub
std::map<int, intptr_t> g_peers;                  // a connection -> its socket's handle
intptr_t g_next_hub = 1;
int g_next_peer = 1;

constexpr int kDatagramMax = 65536;
uint8_t g_staging[kDatagramMax];  // the page's main thread only: where a datagram that came is put for mpnet_rtc_got

std::shared_ptr<Hub> hub_of(intptr_t fd) {
    std::lock_guard<std::mutex> lock(g_m);
    auto it = g_hubs.find(fd);
    return it == g_hubs.end() ? nullptr : it->second;
}

emscripten::ProxyingQueue& queue() {
    static emscripten::ProxyingQueue q;
    return q;
}

// Runs fn on the page's main thread and waits for it.
void on_main(const std::function<void()>& fn) {
    if (emscripten_is_main_runtime_thread())
        fn();
    else
        queue().proxySync(emscripten_main_runtime_thread_id(), fn);
}

// Runs fn on the page's main thread, later.
void on_main_later(std::function<void()> fn) {
    if (emscripten_is_main_runtime_thread())
        fn();
    else
        queue().proxyAsync(emscripten_main_runtime_thread_id(), std::move(fn));
}

// A peer's stand-in address (webrtc.h): 0.x.y.z, port 1. Never a real one, never ip 0 ("none").
bool is_peer_addr(Addr a) { return a.ip != 0 && (a.ip >> 24) == 0 && a.port == 1; }

}  // namespace

}  // namespace netplay

// A datagram came on a channel (the page's main thread, from its JS below).
extern "C" EMSCRIPTEN_KEEPALIVE void mpnet_rtc_got(int peer, int size) {
    using namespace netplay;
    std::shared_ptr<Hub> hub;
    {
        std::lock_guard<std::mutex> lock(g_m);
        auto it = g_peers.find(peer);
        if (it == g_peers.end()) return;
        auto h = g_hubs.find(it->second);
        if (h != g_hubs.end()) hub = h->second;
    }
    if (!hub || size < 0 || size > kDatagramMax) return;
    {
        std::lock_guard<std::mutex> lock(hub->m);
        if (hub->in.size() >= 4096) return;  // nobody reads: drop, as a full UDP buffer does
        hub->in.push_back(Datagram{rtc::peer_addr(peer), std::vector<uint8_t>(g_staging, g_staging + size)});
    }
    hub->cv.notify_all();
}

// The page's side, run on its main thread. Each connection is one RTCPeerConnection with one channel, negotiated
// (id 0 on both sides, so neither waits for the other to announce it), unordered and never resent.
EM_JS_DEPS(mpnet_rtc, "$UTF8ToString,$stringToUTF8,$lengthBytesUTF8");

EM_JS(void, mpnet_js_new, (int peer, const char* ice, uint8_t* staging), {
    var R = globalThis.__mpnetRtc || (globalThis.__mpnetRtc = {});
    var e = {state: 'new', why: "", local: false};
    R[peer] = e;
    try {
        e.pc = new RTCPeerConnection({iceServers: JSON.parse(UTF8ToString(ice))});
        e.dc = e.pc.createDataChannel('mpnet', {negotiated: true, id: 0, ordered: false, maxRetransmits: 0});
    } catch (x) {
        e.state = 'failed';
        e.why = 'this browser has no WebRTC (' + x + ')';
        return;
    }
    e.dc.binaryType = 'arraybuffer';
    e.dc.onopen = function() { if (e.state != 'failed') e.state = 'open'; };
    e.dc.onclose = function() { if (e.state == 'open') e.state = 'closed'; };
    e.dc.onmessage = function(m) {
        if (!(m.data instanceof ArrayBuffer) || m.data.byteLength > 65536) return;
        HEAPU8.set(new Uint8Array(m.data), staging);
        _mpnet_rtc_got(peer, m.data.byteLength);
    };
    e.pc.onconnectionstatechange = function() {
        if (e.pc.connectionState == 'failed' && e.state != 'open') {
            e.state = 'failed';
            e.why = 'the browsers found no way through to each other';
        }
    };
});

EM_JS(void, mpnet_js_offer, (int peer), {
    var e = globalThis.__mpnetRtc[peer];
    if (!e || !e.pc) return;
    e.pc.createOffer()
        .then(function(o) { return e.pc.setLocalDescription(o); })
        .then(function() { e.local = true; })
        .catch(function(x) { e.state = 'failed'; e.why = String(x); });
});

EM_JS(void, mpnet_js_answer, (int peer, const char* sdp), {
    var e = globalThis.__mpnetRtc[peer];
    if (!e || !e.pc) return;
    e.pc.setRemoteDescription({type: 'offer', sdp: UTF8ToString(sdp)})
        .then(function() { return e.pc.createAnswer(); })
        .then(function(a) { return e.pc.setLocalDescription(a); })
        .then(function() { e.local = true; })
        .catch(function(x) { e.state = 'failed'; e.why = 'its offer was refused (' + x + ')'; });
});

EM_JS(void, mpnet_js_take_answer, (int peer, const char* sdp), {
    var e = globalThis.__mpnetRtc[peer];
    if (!e || !e.pc) return;
    e.pc.setRemoteDescription({type: 'answer', sdp: UTF8ToString(sdp)})
        .catch(function(x) { e.state = 'failed'; e.why = 'the answer was refused (' + x + ')'; });
});

// 1 with the description in out once it holds its addresses (gathering complete, or `now`); 0 not yet; -1 failed
// (the reason in out); -2 too long for out.
EM_JS(int, mpnet_js_local, (int peer, int now, char* out, int cap), {
    var e = globalThis.__mpnetRtc[peer];
    if (!e) { stringToUTF8('the connection is gone', out, cap); return -1; }
    if (e.state == 'failed') { stringToUTF8(e.why, out, cap); return -1; }
    if (!e.local || (e.pc.iceGatheringState != 'complete' && !now)) return 0;
    var s = e.pc.localDescription.sdp;
    if (lengthBytesUTF8(s) + 1 > cap) return -2;
    stringToUTF8(s, out, cap);
    return 1;
});

// 1 open, 0 not yet, -1 failed or closed (the reason in why).
EM_JS(int, mpnet_js_state, (int peer, char* why, int cap), {
    var e = globalThis.__mpnetRtc[peer];
    if (!e) { stringToUTF8('the connection is gone', why, cap); return -1; }
    if (e.state == 'open') return 1;
    if (e.state == 'failed' || e.state == 'closed') {
        stringToUTF8(e.why || 'the connection closed', why, cap);
        return -1;
    }
    return 0;
});

EM_JS(void, mpnet_js_send, (int peer, const uint8_t* p, int n), {
    var e = globalThis.__mpnetRtc && globalThis.__mpnetRtc[peer];
    if (!e || !e.dc || e.dc.readyState != 'open') return;
    try {
        e.dc.send(HEAPU8.slice(p, p + n));  // a copy: a channel takes no view of shared memory
    } catch (x) {
        // its buffer is full: dropped, as a datagram would be
    }
});

EM_JS(void, mpnet_js_close, (int peer), {
    var e = globalThis.__mpnetRtc && globalThis.__mpnetRtc[peer];
    if (!e) return;
    delete globalThis.__mpnetRtc[peer];
    try { if (e.pc) e.pc.close(); } catch (x) {}
});

// The page's URL's MPNET_ parameters, as "NAME=value" lines.
EM_JS(void, mpnet_js_query, (char* out, int cap), {
    var lines = "";
    try {
        new URLSearchParams(location.search).forEach(function(v, k) {
            if (k.indexOf('MPNET_') == 0) lines += k + '=' + v + '\n';
        });
    } catch (x) {
    }
    stringToUTF8(lines, out, cap);
});

// The wasm's build_id section (a length, then the id) in out: its size, 0 for none. Every thread of a page has the
// module, so any may ask.
EM_JS(int, mpnet_js_build_id, (uint8_t* out, int cap), {
    try {
        var s = WebAssembly.Module.customSections(wasmModule, 'build_id');
        if (!s.length) return 0;
        var b = new Uint8Array(s[0]);
        if (b.length < 2 || b[0] != b.length - 1 || b.length - 1 > cap) return 0;
        HEAPU8.set(b.subarray(1), out);
        return b.length - 1;
    } catch (x) {
        return 0;
    }
});

namespace {

// A page has no environment of its own: the MPNET_ parameters in its address are it (?MPNET_ONLINE=1&MPNET_LOG=...),
// set as the program starts, on the page's thread, before anything reads them.
__attribute__((constructor)) void page_environment() {
    if (!emscripten_is_main_runtime_thread()) return;
    std::vector<char> out(4096);
    mpnet_js_query(out.data(), int(out.size()));
    std::string all = out.data();
    size_t at = 0;
    while (at < all.size()) {
        size_t end = all.find('\n', at);
        if (end == std::string::npos) end = all.size();
        std::string line = all.substr(at, end - at);
        size_t eq = line.find('=');
        if (eq != std::string::npos) setenv(line.substr(0, eq).c_str(), line.substr(eq + 1).c_str(), 1);
        at = end + 1;
    }
}

}  // namespace

namespace netplay {

std::vector<uint8_t> page_build_id() {
    std::vector<uint8_t> id(64);
    id.resize(size_t(mpnet_js_build_id(id.data(), int(id.size()))));
    return id;
}

// ---- the room's socket ----

// (Its destructor and moves are udp.cpp's, the same for both.)

bool UdpSocket::open(uint16_t) {
    close();
    std::lock_guard<std::mutex> lock(g_m);
    fd_ = g_next_hub++;
    g_hubs[fd_] = std::make_shared<Hub>();
    return true;
}

bool UdpSocket::is_open() const { return fd_ != -1; }

void UdpSocket::close() {
    if (fd_ == -1) return;
    std::vector<int> peers;
    {
        std::lock_guard<std::mutex> lock(g_m);
        g_hubs.erase(fd_);
        for (auto it = g_peers.begin(); it != g_peers.end();) {
            if (it->second == fd_) {
                peers.push_back(it->first);
                it = g_peers.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (int p : peers) on_main_later([p] { mpnet_js_close(p); });
    fd_ = -1;
    seal_.reset();
}

bool UdpSocket::put(Addr to, const void* data, size_t size) {
    if (!is_peer_addr(to) || size > size_t(kDatagramMax)) return false;
    const int peer = int(to.ip);
    {
        std::lock_guard<std::mutex> lock(g_m);
        auto it = g_peers.find(peer);
        if (it == g_peers.end() || it->second != fd_) return false;
    }
    std::vector<uint8_t> copy((const uint8_t*)data, (const uint8_t*)data + size);
    on_main_later([peer, copy = std::move(copy)] { mpnet_js_send(peer, copy.data(), int(copy.size())); });
    return true;
}

int UdpSocket::get(void* buf, size_t cap, Addr& from, int timeout_ms) {
    std::shared_ptr<Hub> hub = hub_of(fd_);
    if (!hub) return -1;
    std::unique_lock<std::mutex> lock(hub->m);
    if (!hub->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms > 0 ? timeout_ms : 0),
                          [&] { return !hub->in.empty(); }))
        return 0;
    Datagram d = std::move(hub->in.front());
    hub->in.pop_front();
    lock.unlock();
    size_t n = d.bytes.size() < cap ? d.bytes.size() : cap;
    memcpy(buf, d.bytes.data(), n);
    from = d.from;
    return int(n);
}

bool UdpSocket::connect(Addr) { return false; }  // nothing here uses it
bool UdpSocket::send(const void*, size_t) { return false; }

Addr UdpSocket::local_addr() const { return Addr{0, 1}; }
bool UdpSocket::open6(Addr) { return false; }  // the browsers pick the way, IPv6 included
Addr UdpSocket::local_addr6() const { return {}; }

intptr_t UdpSocket::release() {
    intptr_t fd = fd_;
    fd_ = -1;
    return fd;
}

namespace rtc {

namespace {

std::string json_text(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if ((unsigned char)c >= 0x20) o += c;
    }
    return o + "\"";
}

// A new connection on the socket `fd`.
int new_peer(intptr_t fd) {
    int peer;
    {
        std::lock_guard<std::mutex> lock(g_m);
        peer = g_next_peer++;
        g_peers[peer] = fd;
    }
    std::string ice = "[";
    for (const std::string& url : ice_servers()) ice += (ice.size() > 1 ? "," : "") + std::string("{\"urls\":") +
                                                       json_text(url) + "}";
    ice += "]";
    on_main([&] { mpnet_js_new(peer, ice.c_str(), g_staging); });
    return peer;
}

bool local_sdp(int peer, std::string& sdp, std::string& why, int gather_ms) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(gather_ms);
    std::vector<char> out(16384);
    for (;;) {
        const bool now = std::chrono::steady_clock::now() >= until;
        int r = 0;
        on_main([&] { r = mpnet_js_local(peer, now ? 1 : 0, out.data(), int(out.size())); });
        if (r == 1) {
            sdp = out.data();
            return true;
        }
        if (r == -2) {
            why = "the connection's description is too long";
            return false;
        }
        if (r < 0) {
            why = out.data();
            return false;
        }
        if (now) {  // still no description at all
            why = "the browser made no connection in time";
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

}  // namespace

std::vector<std::string> ice_servers() {
    std::vector<std::string> out;
    if (const char* env = std::getenv("MPNET_STUN"); env && *env) {
        std::string list = env;
        size_t at = 0;
        while (at <= list.size()) {
            size_t end = list.find(',', at);
            if (end == std::string::npos) end = list.size();
            if (end > at && list.compare(at, end - at, "off") != 0) out.push_back("stun:" + list.substr(at, end - at));
            at = end + 1;
        }
        return out;
    }
    return {"stun:stun.l.google.com:19302", "stun:stun1.l.google.com:19302", "stun:stun.cloudflare.com:3478"};
}

Addr peer_addr(int peer) { return Addr{uint32_t(peer) & 0xFFFFFFu, 1}; }

bool offer(const UdpSocket& sock, int& peer, std::string& sdp, std::string& why, int gather_ms) {
    peer = new_peer(sock.native());
    on_main([&] { mpnet_js_offer(peer); });
    if (local_sdp(peer, sdp, why, gather_ms)) return true;
    drop(peer);
    return false;
}

bool take_answer(int peer, const std::string& sdp, std::string& why) {
    on_main([&] { mpnet_js_take_answer(peer, sdp.c_str()); });
    std::vector<char> out(512);
    int r = 0;
    on_main([&] { r = mpnet_js_state(peer, out.data(), int(out.size())); });
    if (r < 0) why = out.data();
    return r >= 0;
}

bool answer(intptr_t sock, const std::string& offer_sdp, int& peer, std::string& sdp, std::string& why, int gather_ms) {
    peer = new_peer(sock);
    on_main([&] { mpnet_js_answer(peer, offer_sdp.c_str()); });
    if (local_sdp(peer, sdp, why, gather_ms)) return true;
    drop(peer);
    return false;
}

bool wait_open(int peer, std::string& why, int timeout_ms) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    std::vector<char> out(512);
    for (;;) {
        int r = 0;
        on_main([&] { r = mpnet_js_state(peer, out.data(), int(out.size())); });
        if (r == 1) return true;
        if (r < 0) {
            why = out.data();
            return false;
        }
        if (std::chrono::steady_clock::now() >= until) {
            why = "nothing came through in " + std::to_string(timeout_ms / 1000) + " s";
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

void drop(int peer) {
    {
        std::lock_guard<std::mutex> lock(g_m);
        g_peers.erase(peer);
    }
    on_main_later([peer] { mpnet_js_close(peer); });
}

}  // namespace rtc

}  // namespace netplay

#endif  // __EMSCRIPTEN__
