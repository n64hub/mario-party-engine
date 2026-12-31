// UPnP on the host: asks the home router to send the room's UDP port from the internet to this PC while the room and
// its match last, so players can join by address:port without anyone forwarding the port by hand.
//
// How: an SSDP search on the home network (M-SEARCH to 239.255.255.250:1900, from a udp.h socket) finds the router
// (an "Internet Gateway Device"); its description file names the control address of its WANIPConnection (or
// WANPPPConnection) service; SOAP calls to it, plain HTTP on the home network (udp.h's TcpStream), ask for the
// router's internet address (GetExternalIPAddress) and add the forward (AddPortMapping: UDP, the port, to this PC's
// address towards the router, for an hour, renewed every 20 minutes). A router that only keeps forwards with no time
// limit (error 725) gets one; a port another PC already has (error 718) moves the forward to one of the next nine.
// A forward of ours on that port (a crashed game's) is replaced. Removing the forward (DeletePortMapping) happens when
// the PortForward goes; a crash leaves it to its hour.
//
// After drwienerful's upnp.c (mario-party-netplay-handover, Copyright (C) 2026 drwienerful, GPL-3.0-or-later): the
// same search, calls, renewal and error handling, written for the engine on its own sockets, so it runs the same on
// Windows and Linux.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "udp.h"

namespace netplay {

// What the router sees as the forward's description: it is how a forward is known as ours.
inline constexpr const char* kUpnpDescription = "Mario Party online play";

struct UpnpOptions {
    Addr search{0xEFFFFFFAu, 1900};  // where the search goes: the SSDP group, or a test's stand-in router
    int search_ms = 2500;            // how long to wait for routers to answer
    int http_ms = 2500;              // each call to the router
};

// The options from the environment: MPNET_UPNP_SSDP=<ip:port> sends the search there (a test's stand-in router).
UpnpOptions upnp_options();
// MPNET_UPNP=0 turns UPnP off.
bool upnp_enabled();

// The router's internet address (host order), asked with no forward made: 0 when it doesn't say, or UPnP is off. Blocks
// for up to about 2 s. A room code names it when it is a shared provider's (udp.h's shared_ip, punch.h).
uint32_t router_internet_ip();

class PortForward {
public:
    // Asks the router to send UDP `port` to this PC. Blocks for up to about 5 s. Null when it didn't, with why: a
    // phrase such as "no router answered (UPnP is off in it, or this network has none)".
    static std::unique_ptr<PortForward> open(uint16_t port, std::string& why, const UpnpOptions& options = upnp_options());
    // Removes the forward, on a thread of its own: returns at once.
    ~PortForward();
    // Leaves the forward on the router when this goes, for a new copy of the program to open again (relaunch.h): it
    // stops renewing it, and the new copy's open() replaces it as ours.
    void keep();
    PortForward(const PortForward&) = delete;
    PortForward& operator=(const PortForward&) = delete;

    uint16_t external_port() const;  // the router's port: `port`, unless another PC had it
    uint32_t external_ip() const;    // the router's internet address (host order), 0 when it didn't say
    // The router's internet address is a home or shared one (10.x, 192.168.x, 100.64.x, ...): another router, or the
    // internet company's, is in front of it, and that one doesn't forward.
    bool behind_another_router() const;
    const std::string& router_name() const;

    struct State;

private:
    explicit PortForward(std::shared_ptr<State> s);
    std::shared_ptr<State> s_;
};

// Internals, for the test (test/upnp.cpp).
namespace upnp_detail {
// The text between <tag> and </tag>, any namespace prefix on the tag; false when there is none.
bool xml_tag(const std::string& xml, const char* tag, std::string& out);
// One HTTP/1.1 request to an http:// URL: the status (-1: no answer), the body in `body_out`.
int http(const std::string& url, const char* method, const std::string& headers, const std::string& body,
         std::string& body_out, int timeout_ms);
bool is_private(uint32_t ip);  // host order
}  // namespace upnp_detail

}  // namespace netplay
