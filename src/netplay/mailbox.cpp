// mailbox.h says what this is.
#include "mailbox.h"

#include "sha256.h"
#include "stun.h"  // random_bytes

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
// Named here, as udp.cpp names ws2_32: a program that links the netplay's objects without the game's CMake (one
// game's objects linked into another's program) has it too, or its link fails on every WinHttp* call.
#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#endif
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#else
#include <dlfcn.h>
#endif

namespace netplay {

// ---- AES-256 (FIPS 197) and GCM (NIST SP 800-38D) ----

namespace {

struct Sbox {
    uint8_t t[256];
    Sbox() {  // the multiplicative inverse in GF(2^8), then the affine map (FIPS 197 §5.1.1), walking the field by 3
        auto rotl = [](uint8_t x, int s) { return uint8_t(x << s | x >> (8 - s)); };
        uint8_t p = 1, q = 1;
        do {
            p = uint8_t(p ^ (p << 1) ^ (p & 0x80 ? 0x1B : 0));  // p * 3
            q ^= uint8_t(q << 1);                                // q / 3
            q ^= uint8_t(q << 2);
            q ^= uint8_t(q << 4);
            if (q & 0x80) q ^= 0x09;
            t[p] = uint8_t(q ^ rotl(q, 1) ^ rotl(q, 2) ^ rotl(q, 3) ^ rotl(q, 4) ^ 0x63);
        } while (p != 1);
        t[0] = 0x63;
    }
};
const Sbox& sbox() {
    static const Sbox s;
    return s;
}

uint8_t xtime(uint8_t x) { return uint8_t(x << 1 ^ (x & 0x80 ? 0x1B : 0)); }

struct Aes256 {
    uint8_t rk[240];
    explicit Aes256(const uint8_t key[32]) {
        const uint8_t* S = sbox().t;
        memcpy(rk, key, 32);
        uint8_t rcon = 1;
        for (int i = 8; i < 60; i++) {
            uint8_t t[4];
            memcpy(t, rk + 4 * (i - 1), 4);
            if (i % 8 == 0) {
                uint8_t f = t[0];
                t[0] = uint8_t(S[t[1]] ^ rcon);
                t[1] = S[t[2]];
                t[2] = S[t[3]];
                t[3] = S[f];
                rcon = xtime(rcon);
            } else if (i % 8 == 4) {
                for (uint8_t& b : t) b = S[b];
            }
            for (int k = 0; k < 4; k++) rk[4 * i + k] = uint8_t(rk[4 * (i - 8) + k] ^ t[k]);
        }
    }
    void encrypt(const uint8_t in[16], uint8_t out[16]) const {
        const uint8_t* S = sbox().t;
        uint8_t s[16], u[16];
        for (int i = 0; i < 16; i++) s[i] = uint8_t(in[i] ^ rk[i]);
        for (int round = 1; round <= 14; round++) {
            for (int c = 0; c < 4; c++)  // SubBytes and ShiftRows: row r moves left by r
                for (int r = 0; r < 4; r++) u[r + 4 * c] = S[s[r + 4 * ((c + r) % 4)]];
            if (round < 14) {
                for (int c = 0; c < 4; c++) {  // MixColumns
                    uint8_t* a = u + 4 * c;
                    uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], all = uint8_t(a0 ^ a1 ^ a2 ^ a3);
                    a[0] = uint8_t(a0 ^ all ^ xtime(uint8_t(a0 ^ a1)));
                    a[1] = uint8_t(a1 ^ all ^ xtime(uint8_t(a1 ^ a2)));
                    a[2] = uint8_t(a2 ^ all ^ xtime(uint8_t(a2 ^ a3)));
                    a[3] = uint8_t(a3 ^ all ^ xtime(uint8_t(a3 ^ a0)));
                }
            }
            for (int i = 0; i < 16; i++) s[i] = uint8_t(u[i] ^ rk[16 * round + i]);
        }
        memcpy(out, s, 16);
    }
};

struct Block128 {
    uint64_t hi = 0, lo = 0;
};
Block128 load128(const uint8_t* p) {
    Block128 b;
    for (int i = 0; i < 8; i++) b.hi = b.hi << 8 | p[i];
    for (int i = 8; i < 16; i++) b.lo = b.lo << 8 | p[i];
    return b;
}
void store128(Block128 b, uint8_t* p) {
    for (int i = 7; i >= 0; i--, b.hi >>= 8) p[i] = uint8_t(b.hi);
    for (int i = 15; i >= 8; i--, b.lo >>= 8) p[i] = uint8_t(b.lo);
}
Block128 gf_mul(Block128 x, Block128 y) {  // SP 800-38D §6.3, bit by bit
    Block128 z, v = y;
    for (int i = 0; i < 128; i++) {
        uint64_t bit = i < 64 ? x.hi >> (63 - i) & 1 : x.lo >> (127 - i) & 1;
        if (bit) {
            z.hi ^= v.hi;
            z.lo ^= v.lo;
        }
        bool lsb = v.lo & 1;
        v.lo = v.lo >> 1 | v.hi << 63;
        v.hi >>= 1;
        if (lsb) v.hi ^= 0xE100000000000000ull;
    }
    return z;
}

// The tag of ciphertext c (n bytes), no associated data.
void gcm_tag(const Aes256& aes, const uint8_t j0[16], const uint8_t* c, size_t n, uint8_t tag[16]) {
    uint8_t zero[16] = {}, h_bytes[16], ej0[16], block[16];
    aes.encrypt(zero, h_bytes);
    Block128 h = load128(h_bytes), y;
    for (size_t at = 0; at < n; at += 16) {
        memset(block, 0, 16);
        memcpy(block, c + at, n - at < 16 ? n - at : 16);
        Block128 b = load128(block);
        y.hi ^= b.hi;
        y.lo ^= b.lo;
        y = gf_mul(y, h);
    }
    y.lo ^= uint64_t(n) * 8;  // len(A) = 0 in the high half, len(C) in bits in the low
    y = gf_mul(y, h);
    aes.encrypt(j0, ej0);
    store128(y, tag);
    for (int i = 0; i < 16; i++) tag[i] ^= ej0[i];
}

void gcm_ctr(const Aes256& aes, const uint8_t j0[16], const uint8_t* in, size_t n, uint8_t* out) {
    uint8_t ctr[16], ks[16];
    memcpy(ctr, j0, 16);
    for (size_t at = 0; at < n; at += 16) {
        for (int i = 15; i >= 12; i--)  // inc32
            if (++ctr[i]) break;
        aes.encrypt(ctr, ks);
        for (size_t i = 0; i < 16 && at + i < n; i++) out[at + i] = uint8_t(in[at + i] ^ ks[i]);
    }
}

void gcm_j0(const uint8_t nonce[12], uint8_t j0[16]) {
    memcpy(j0, nonce, 12);
    j0[12] = j0[13] = j0[14] = 0;
    j0[15] = 1;
}

}  // namespace

void aes256gcm_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, uint8_t* out,
                    uint8_t tag[16]) {
    Aes256 aes(key);
    uint8_t j0[16];
    gcm_j0(nonce, j0);
    gcm_ctr(aes, j0, in, n, out);
    gcm_tag(aes, j0, out, n, tag);
}

bool aes256gcm_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* in, size_t n, const uint8_t tag[16],
                    uint8_t* out) {
    Aes256 aes(key);
    uint8_t j0[16], want[16], diff = 0;
    gcm_j0(nonce, j0);
    gcm_tag(aes, j0, in, n, want);
    for (int i = 0; i < 16; i++) diff |= uint8_t(want[i] ^ tag[i]);
    if (diff) return false;
    gcm_ctr(aes, j0, in, n, out);
    return true;
}

// ---- the notes as text: URL-safe base64 (RFC 4648 §5), no padding ----

namespace {

const char B64U[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string b64u_encode(const uint8_t* b, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = uint32_t(b[i]) << 16 | (i + 1 < n ? uint32_t(b[i + 1]) << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        int chars = i + 2 < n ? 4 : i + 1 < n ? 3 : 2;
        for (int c = 0; c < chars; c++) s += B64U[v >> (18 - 6 * c) & 63];
    }
    return s;
}

bool b64u_decode(std::string_view s, std::vector<uint8_t>& out) {
    uint32_t acc = 0;
    int bits = 0;
    out.clear();
    for (char ch : s) {
        const char* p = ch ? strchr(B64U, ch) : nullptr;
        if (!p) return false;
        acc = acc << 6 | uint32_t(p - B64U);
        bits += 6;
        if (bits >= 8) {
            out.push_back(uint8_t(acc >> (bits - 8)));
            bits -= 8;
        }
    }
    return true;
}

// ---- HTTP, the system's ----

[[maybe_unused]] const char* const kUserAgent = "mario-party-engine-netplay";  // (a page's is the browser's)

// Stops a stream from another thread.
struct Cancel {
    std::mutex m;
    bool stopped = false;
    void* request = nullptr;  // Windows: the stream's open request, closed to end a read waiting in it
};

#ifdef _WIN32

struct WinRequest {
    HINTERNET session = nullptr, connection = nullptr, request = nullptr;
    ~WinRequest() {
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
    }
};

std::wstring widen(const std::string& s) {
    std::wstring w(s.size() + 1, L'\0');
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), int(w.size()));
    w.resize(n > 0 ? size_t(n - 1) : 0);
    return w;
}

// Opens method url and sends body; on a 2xx answer, true with the request in r.
bool win_open(const std::string& url, const wchar_t* method, const std::string& body, int receive_ms, WinRequest& r,
              std::string& why) {
    std::wstring wurl = widen(url);
    wchar_t host[256] = {}, path[1024] = {};
    URL_COMPONENTS u = {};
    u.dwStructSize = sizeof u;
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = path;
    u.dwUrlPathLength = 1024;
    u.dwExtraInfoLength = 1;  // the query stays on the path
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &u)) {
        why = "the mailbox's address (" + url + ") can't be read";
        return false;
    }
    std::wstring full = std::wstring(path) + std::wstring(u.lpszExtraInfo ? u.lpszExtraInfo : L"", u.dwExtraInfoLength);
    r.session = WinHttpOpen(widen(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
    if (!r.session)
        r.session = WinHttpOpen(widen(kUserAgent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
    if (!r.session) {
        why = "the system's HTTP (WinHTTP) didn't start";
        return false;
    }
    WinHttpSetTimeouts(r.session, 8000, 8000, 8000, receive_ms);
    r.connection = WinHttpConnect(r.session, host, u.nPort, 0);
    if (r.connection)
        r.request = WinHttpOpenRequest(r.connection, method, full.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    const wchar_t* headers = L"X-Firebase: no\r\n";
    DWORD code = 0, len = sizeof code;
    if (!r.request ||
        !WinHttpSendRequest(r.request, headers, DWORD(-1L), body.empty() ? WINHTTP_NO_REQUEST_DATA : (void*)body.data(),
                            DWORD(body.size()), DWORD(body.size()), 0) ||
        !WinHttpReceiveResponse(r.request, nullptr)) {
        why = "the mailbox's server didn't answer (Windows error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (!WinHttpQueryHeaders(r.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX) ||
        code < 200 || code >= 300) {
        why = "the mailbox's server answered HTTP " + std::to_string(code);
        return false;
    }
    return true;
}

bool http_post(const std::string& url, const std::string& body, int timeout_ms, std::string& why) {
    WinRequest r;
    (void)timeout_ms;  // WinHTTP's own timeouts (8 s a step) bound it
    return win_open(url, L"POST", body, 8000, r, why);
}

bool http_stream(const std::string& url, const std::function<void()>& opened,
                 const std::function<void(const char*, size_t)>& got, Cancel& cancel, std::string& why) {
    WinRequest r;
    // ntfy sends a keepalive line every 45 s: twice that without a byte, the stream is dead
    bool ok = win_open(url, L"GET", "", 90000, r, why);
    {
        std::lock_guard<std::mutex> lock(cancel.m);
        if (cancel.stopped) return true;
        if (ok) cancel.request = r.request;
    }
    if (!ok) return false;
    opened();
    char buf[2048];
    for (;;) {
        DWORD avail = 0, n = 0;
        // waits for some data (a plain read would wait for the whole buffer); stop() closes the request to end it
        if (!WinHttpQueryDataAvailable(r.request, &avail) || !avail) break;
        if (!WinHttpReadData(r.request, buf, avail < sizeof buf ? avail : DWORD(sizeof buf), &n) || !n) break;
        got(buf, n);
    }
    std::lock_guard<std::mutex> lock(cancel.m);
    if (cancel.request) {
        cancel.request = nullptr;
    } else {
        r.request = nullptr;  // stop() closed it
    }
    why = "the mailbox's server ended the stream";
    return false;
}

void stop_stream(Cancel& cancel) {
    std::lock_guard<std::mutex> lock(cancel.m);
    cancel.stopped = true;
    if (cancel.request) WinHttpCloseHandle(HINTERNET(cancel.request));
    cancel.request = nullptr;
}

#elif defined(__EMSCRIPTEN__)  // a page: XMLHttpRequest, synchronous, on the calling thread (a worker)

// The status (0: no answer at all, the reason in why), and for a GET the body in body. A worker may wait on a request,
// and every caller here is one (the room's threads, the menu's worker): the page's own thread never waits.
EM_JS(int, mpnet_js_http, (const char* method, const char* url, const char* body, int timeout_ms, char* out, int cap,
                           char* why, int why_cap),
      {
          try {
              var x = new XMLHttpRequest();
              x.open(UTF8ToString(method), UTF8ToString(url), false);
              if (timeout_ms > 0) x.timeout = timeout_ms;
              x.setRequestHeader('X-Firebase', 'no');
              x.send(body ? UTF8ToString(body) : null);
              var t = x.responseText || "";
              if (lengthBytesUTF8(t) + 1 > cap) t = t.substring(t.lastIndexOf('\n', cap / 4));
              stringToUTF8(t, out, cap);
              return x.status;
          } catch (e) {
              stringToUTF8(String(e && e.name || e), why, why_cap);
              return 0;
          }
      });
EM_JS_DEPS(mpnet_mailbox, "$UTF8ToString,$stringToUTF8,$lengthBytesUTF8");

namespace {
bool web_request(const char* method, const std::string& url, const std::string* body, int timeout_ms,
                 std::string& got, std::string& why) {
    std::vector<char> out(256 * 1024), w(256);
    int status = mpnet_js_http(method, url.c_str(), body ? body->c_str() : nullptr, timeout_ms, out.data(),
                               int(out.size()), w.data(), int(w.size()));
    if (status == 0) {
        why = std::string("no answer (") + w.data() + ")";
        return false;
    }
    if (status < 200 || status >= 300) {
        why = "the server answered HTTP " + std::to_string(status);
        return false;
    }
    got = out.data();
    return true;
}
}  // namespace

bool http_post(const std::string& url, const std::string& body, int timeout_ms, std::string& why) {
    std::string got;
    return web_request("POST", url, &body, timeout_ms, got, why);
}

// A page can't hold a request open and read it as it comes from a worker, so it asks every second for what is there
// (ntfy's poll=1: the same lines as the stream, then the end); the reader skips the notes it has (by their ids).
bool http_stream(const std::string& url, const std::function<void()>& opened,
                 const std::function<void(const char*, size_t)>& got, Cancel& cancel, std::string& why) {
    const std::string poll = url + (url.find('?') == std::string::npos ? "?" : "&") + "poll=1";
    for (bool first = true;; first = false) {
        {
            std::lock_guard<std::mutex> lock(cancel.m);
            if (cancel.stopped) return true;
        }
        std::string body;
        if (!web_request("GET", poll, nullptr, 8000, body, why)) return false;
        if (first) opened();
        body += '\n';
        got(body.data(), body.size());
        for (int i = 0; i < 10; i++) {
            {
                std::lock_guard<std::mutex> lock(cancel.m);
                if (cancel.stopped) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

void stop_stream(Cancel& cancel) {
    std::lock_guard<std::mutex> lock(cancel.m);
    cancel.stopped = true;
}

#else  // libcurl, loaded when first used

struct Curl {
    void* lib = nullptr;
    void* (*easy_init)() = nullptr;
    int (*easy_setopt)(void*, int, ...) = nullptr;
    int (*easy_perform)(void*) = nullptr;
    void (*easy_cleanup)(void*) = nullptr;
    int (*easy_getinfo)(void*, int, ...) = nullptr;
    void* (*slist_append)(void*, const char*) = nullptr;
    void (*slist_free_all)(void*) = nullptr;
    const char* (*easy_strerror)(int) = nullptr;
};

// curl.h's numbers (stable since libcurl 7.32)
enum : int {
    kWriteData = 10001, kUrl = 10002, kPostFields = 10015, kUserAgentOpt = 10018, kHttpHeader = 10023,
    kXferInfoData = 10057, kWriteFunction = 20011, kXferInfoFunction = 20219, kLowSpeedLimit = 19,
    kLowSpeedTime = 20, kNoProgress = 43, kFailOnError = 45, kPostFieldSize = 60, kNoSignal = 99,
    kTimeoutMs = 155, kConnectTimeoutMs = 156, kInfoResponseCode = 0x200002,
};

// The program's end while a request runs. A closed mailbox's reader is still in its request for up to a second, and a
// program that ended in that second (a room code refused, and the game closed) pulled libcurl's TLS library from under
// it: OpenSSL frees itself as the program ends, and the reader, still using it, crashed the program there.
std::atomic<int> curl_calls{0};  // the requests running now, on any thread
std::atomic<bool> curl_leaving{false};

// Ends every request, and waits for them: each asks curl_progress at least once a second. Not for longer than that
// takes, as a request stuck in a name's lookup asks nothing.
void curl_leave() {
    curl_leaving = true;
    for (int i = 0; i < 150 && curl_calls > 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

struct CurlRunning {
    CurlRunning() { curl_calls++; }
    ~CurlRunning() { curl_calls--; }
};

const Curl* curl() {
    static Curl c;
    static std::once_flag once;
    std::call_once(once, [] {
        for (const char* name : {"libcurl.so.4", "libcurl.so", "libcurl-gnutls.so.4", "libcurl.4.dylib",
                                 "libcurl.dylib"}) {
            if ((c.lib = dlopen(name, RTLD_NOW | RTLD_LOCAL))) break;
        }
        if (!c.lib) return;
        auto sym = [](const char* n) { return dlsym(c.lib, n); };
        int (*global_init)(long) = reinterpret_cast<int (*)(long)>(sym("curl_global_init"));
        c.easy_init = reinterpret_cast<void* (*)()>(sym("curl_easy_init"));
        c.easy_setopt = reinterpret_cast<int (*)(void*, int, ...)>(sym("curl_easy_setopt"));
        c.easy_perform = reinterpret_cast<int (*)(void*)>(sym("curl_easy_perform"));
        c.easy_cleanup = reinterpret_cast<void (*)(void*)>(sym("curl_easy_cleanup"));
        c.easy_getinfo = reinterpret_cast<int (*)(void*, int, ...)>(sym("curl_easy_getinfo"));
        c.slist_append = reinterpret_cast<void* (*)(void*, const char*)>(sym("curl_slist_append"));
        c.slist_free_all = reinterpret_cast<void (*)(void*)>(sym("curl_slist_free_all"));
        c.easy_strerror = reinterpret_cast<const char* (*)(int)>(sym("curl_easy_strerror"));
        if (!global_init || !c.easy_init || !c.easy_setopt || !c.easy_perform || !c.easy_cleanup || !c.easy_getinfo ||
            !c.slist_append || !c.slist_free_all || !c.easy_strerror || global_init(3 /* CURL_GLOBAL_DEFAULT */) != 0) {
            c.easy_init = nullptr;
            return;
        }
        std::atexit(curl_leave);  // after libcurl's start, which sets OpenSSL's own end: the last set runs first
    });
    return c.easy_init ? &c : nullptr;
}

struct CurlCall {
    const std::function<void(const char*, size_t)>* got = nullptr;
    const std::function<void()>* opened = nullptr;
    Cancel* cancel = nullptr;
    bool open = false;
};

size_t curl_write(char* p, size_t size, size_t count, void* user) {
    auto* call = static_cast<CurlCall*>(user);
    if (!call->open && call->opened) (*call->opened)();
    call->open = true;
    if (call->got) (*call->got)(p, size * count);
    return size * count;
}

int curl_progress(void* user, int64_t, int64_t, int64_t, int64_t) {  // about once a second, data or not
    auto* call = static_cast<CurlCall*>(user);
    if (curl_leaving) return 1;
    if (!call->cancel) return 0;
    std::lock_guard<std::mutex> lock(call->cancel->m);
    return call->cancel->stopped ? 1 : 0;
}

bool curl_run(const std::string& url, const std::string* body, long timeout_ms, CurlCall& call, std::string& why) {
    const Curl* c = curl();
    if (!c) {
        why = "room codes need libcurl (the libcurl4 package), which this system doesn't have";
        return false;
    }
    CurlRunning running;  // counted before the look at curl_leaving: curl_leave sees it, or it sees curl_leave
    if (curl_leaving) {
        why = "the game is closing";
        return false;
    }
    void* h = c->easy_init();
    if (!h) {
        why = "libcurl didn't start";
        return false;
    }
    void* headers = c->slist_append(nullptr, "X-Firebase: no");
    c->easy_setopt(h, kUrl, url.c_str());
    c->easy_setopt(h, kUserAgentOpt, kUserAgent);
    c->easy_setopt(h, kHttpHeader, headers);
    c->easy_setopt(h, kNoSignal, 1L);
    c->easy_setopt(h, kFailOnError, 1L);
    c->easy_setopt(h, kConnectTimeoutMs, 8000L);
    if (timeout_ms) c->easy_setopt(h, kTimeoutMs, timeout_ms);
    c->easy_setopt(h, kLowSpeedLimit, 1L);  // ntfy's keepalive line comes every 45 s: 90 s without a byte is dead
    c->easy_setopt(h, kLowSpeedTime, 90L);
    c->easy_setopt(h, kWriteFunction, &curl_write);
    c->easy_setopt(h, kWriteData, &call);
    c->easy_setopt(h, kNoProgress, 0L);
    c->easy_setopt(h, kXferInfoFunction, &curl_progress);
    c->easy_setopt(h, kXferInfoData, &call);
    if (body) {
        c->easy_setopt(h, kPostFields, body->c_str());
        c->easy_setopt(h, kPostFieldSize, long(body->size()));
    }
    int res = c->easy_perform(h);
    long code = 0;
    c->easy_getinfo(h, kInfoResponseCode, &code);
    c->easy_cleanup(h);
    c->slist_free_all(headers);
    if (res != 0) {
        why = code >= 300 ? "the mailbox's server answered HTTP " + std::to_string(code)
                          : std::string("the mailbox's server didn't answer (") + c->easy_strerror(res) + ")";
        return false;
    }
    return true;
}

bool http_post(const std::string& url, const std::string& body, int timeout_ms, std::string& why) {
    CurlCall call;
    return curl_run(url, &body, timeout_ms, call, why);
}

bool http_stream(const std::string& url, const std::function<void()>& opened,
                 const std::function<void(const char*, size_t)>& got, Cancel& cancel, std::string& why) {
    CurlCall call;
    call.got = &got;
    call.opened = &opened;
    call.cancel = &cancel;
    if (!curl_run(url, nullptr, 0, call, why)) return false;
    why = "the mailbox's server ended the stream";
    return false;
}

void stop_stream(Cancel& cancel) {
    std::lock_guard<std::mutex> lock(cancel.m);
    cancel.stopped = true;
}

#endif

// The value of "key":"..." in a line of ntfy's JSON, spaces allowed around the colon. The values read here (ids,
// "message", base64url notes) never hold an escape, so one that does is refused rather than undone.
bool json_string(std::string_view line, std::string_view key, std::string& out) {
    const std::string pat = "\"" + std::string(key) + "\"";
    size_t at = 0;
    for (size_t from = 0;; from = at) {  // the key, not a value that happens to be the same word ("event":"message")
        size_t found = line.find(pat, from);
        if (found == std::string_view::npos) return false;
        at = found + pat.size();
        while (at < line.size() && line[at] == ' ') at++;
        if (at < line.size() && line[at] == ':') break;
    }
    at++;
    while (at < line.size() && line[at] == ' ') at++;
    if (at >= line.size() || line[at] != '"') return false;
    at++;
    size_t end = line.find('"', at);
    if (end == std::string_view::npos) return false;
    out.assign(line.substr(at, end - at));
    return out.find('\\') == std::string::npos;
}

// A note's text: a punch line is under 200 bytes; a page's WebRTC offer or answer (webrtc.h) up to about 2 KB. Sealed
// and in base64url, the largest is 4,038 characters: under ntfy's 4,096, past which a note becomes an attachment.
constexpr size_t kNoteMax = 3000;

}  // namespace

std::string mailbox_server() {
    const char* env = std::getenv("MPNET_MAILBOX");
#ifdef __EMSCRIPTEN__
    // ntfy.sh refuses a page's notes (403 "blocked" to anything sent with an Origin header): a page has none but the
    // one it is given
    std::string s = env && *env ? env : "off";
#else
    std::string s = env && *env ? env : "https://ntfy.sh";
#endif
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s == "off" ? "" : s;
}

bool mailbox_parse_line(std::string_view line, std::string& id, std::string& message) {
    std::string event;
    return json_string(line, "event", event) && event == "message" && json_string(line, "id", id) &&
           json_string(line, "message", message);
}

// ---- the mailbox ----

struct Mailbox::State {
    std::string server, topic;
    uint8_t key[32];
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::string> inbox;
    std::set<std::string> seen;  // ntfy's ids: a stream opened again reads every note again (since=all)
    std::string trouble;
    Cancel cancel;
    std::thread reader;
    std::string partial;  // the stream's line so far

    void got_line(std::string_view line) {
        std::string id, message;
        if (!mailbox_parse_line(line, id, message)) return;
        std::vector<uint8_t> raw;
        if (!b64u_decode(message, raw) || raw.size() < 28 || raw.size() > 28 + kNoteMax) return;
        size_t n = raw.size() - 28;
        std::string text(n, '\0');
        if (!aes256gcm_open(key, raw.data(), raw.data() + 12, n, raw.data() + 12 + n, (uint8_t*)text.data())) return;
        std::lock_guard<std::mutex> lock(m);
        if (!seen.insert(id).second) return;
        inbox.push_back(std::move(text));
        cv.notify_all();
    }

    void got(const char* p, size_t n) {
        for (size_t i = 0; i < n; i++) {
            if (p[i] != '\n') {
                if (partial.size() < 16384) partial += p[i];
                continue;
            }
            got_line(partial);
            partial.clear();
        }
    }

    bool stopped() {
        std::lock_guard<std::mutex> lock(cancel.m);
        return cancel.stopped;
    }

    void read() {
        const std::string url = server + "/" + topic + "/json?since=all";
        while (!stopped()) {
            std::string why;
            partial.clear();
            bool ended = http_stream(
                url,
                [this] {
                    std::lock_guard<std::mutex> lock(m);
                    trouble.clear();
                },
                [this](const char* p, size_t n) { got(p, n); }, cancel, why);
            if (ended || stopped()) break;
            {
                std::lock_guard<std::mutex> lock(m);
                trouble = why;
            }
            for (int i = 0; i < 20 && !stopped(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
};

Mailbox::Mailbox(const uint8_t* secret, size_t size, std::string server) : s_(std::make_shared<State>()) {
    s_->server = std::move(server);
    auto derive = [&](const char* label) {
        std::vector<uint8_t> b(secret, secret + size);
        b.insert(b.end(), label, label + strlen(label));
        return sha256(b.data(), b.size());
    };
    auto t = derive("mpnet-topic");
    s_->topic = "mpnet-" + hex(t.data(), 12);
    auto k = derive("mpnet-aes");
    memcpy(s_->key, k.data(), 32);
    auto s = s_;
    s_->reader = std::thread([s] { s->read(); });
}

Mailbox::~Mailbox() {
    stop_stream(s_->cancel);
    // The reader ends by itself (at once on Windows, within a second with libcurl), holding the state until then: a
    // room starting its match must not wait for it, or the guests' first pings are answered late.
    if (s_->reader.joinable()) s_->reader.detach();
}

bool Mailbox::post(std::string_view text, std::string& why, int timeout_ms) {
    if (text.size() > kNoteMax) {
        why = "the note is too long";
        return false;
    }
    std::vector<uint8_t> sealed(12 + text.size() + 16);
    random_bytes(sealed.data(), 12);
    aes256gcm_seal(s_->key, sealed.data(), (const uint8_t*)text.data(), text.size(), sealed.data() + 12,
                   sealed.data() + 12 + text.size());
    return http_post(s_->server + "/" + s_->topic, b64u_encode(sealed.data(), sealed.size()), timeout_ms, why);
}

bool Mailbox::take(std::string& text, int timeout_ms) {
    std::unique_lock<std::mutex> lock(s_->m);
    if (!s_->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&] { return !s_->inbox.empty(); }))
        return false;
    text = std::move(s_->inbox.front());
    s_->inbox.pop_front();
    return true;
}

std::string Mailbox::trouble() const {
    std::lock_guard<std::mutex> lock(s_->m);
    return s_->trouble;
}

const std::string& Mailbox::topic() const { return s_->topic; }

}  // namespace netplay
