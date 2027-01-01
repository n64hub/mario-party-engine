// room_open.h says what this is. The address line's wording and the port's checks are from drwienerful's
// mario-party-netplay-handover (docs/netplay-ui.md), Copyright (C) 2026 drwienerful, GPL-3.0-or-later.
#include "room_open.h"

#include <cstdlib>
#include <mutex>
#include <thread>
#include <utility>

#include "punch.h"
#include "stun.h"
#include "udp.h"
#include "upnp.h"

namespace netplay {

namespace {

// This machine's public address as a STUN server sees it (0 when none answers), from `sock` before it carries
// anything else.
uint32_t public_ip(UdpSocket& sock) {
    for (int i = 0; kDefaultStunServers[i]; i++) {
        std::string s = kDefaultStunServers[i];
        size_t colon = s.rfind(':');
        Addr server, mapped;
        if (!resolve(s.substr(0, colon).c_str(), uint16_t(std::atoi(s.c_str() + colon + 1)), server)) continue;
        if (stun_query(sock, server, mapped, 1500)) return mapped.ip;
    }
    return 0;
}

std::string ip_text(uint32_t ip) {
    Addr a{ip, 0};
    std::string s = to_string(a);
    return s.substr(0, s.rfind(':'));
}

// Where players join: the address to send them, and the line with every one.
void say_where(OpenedRoom& out, uint16_t port, uint32_t ip, uint32_t lan) {
    // the router's port: another PC may have had ours
    const uint16_t outside = out.forward ? out.forward->external_port() : port;
    const std::string here = lan && lan != ip ? ip_text(lan) + ":" + std::to_string(port) : "";
    out.address = ip ? ip_text(ip) + ":" + std::to_string(outside) : here;
    if (out.address.empty()) return;
    out.where = "Players join at " + out.address;
    if (ip && !here.empty()) out.where += ", or on this network at " + here;
    out.where += ".";
}

// Whether the router was made to send the port here (UPnP: `forward`, or why not in upnp_why; neither when it is off).
std::string router_line(uint16_t port, const PortForward* forward, const std::string& upnp_why) {
    const uint16_t outside = forward ? forward->external_port() : port;
    std::string line;
    std::string p = "UDP port " + std::to_string(port);
    if (forward && forward->behind_another_router()) {
        line += "Your router opened UDP port " + std::to_string(outside) +
                " (UPnP), but another router is in front of it (or your internet company's), and that one must send "
                "the port on to it too.";
    } else if (forward) {
        line += "Your router opened UDP port " + std::to_string(outside) + " (UPnP)";
        line += outside != port ? std::string(", as another PC has ") + p + "." : ".";
    } else if (!upnp_why.empty()) {
        line += "UPnP could not open the port: " + upnp_why + ". Forward " + p + " to this PC on your router by hand.";
    } else {
        line += "Your router must send " + p + " to this PC.";
    }
    return line;
}

}  // namespace

bool parse_host(const std::string& text, Addr& out) {
    size_t colon = text.rfind(':');
    if (colon == std::string::npos || colon == 0) return false;
    std::string host = text.substr(0, colon);
    int port = std::atoi(text.c_str() + colon + 1);
    if (port <= 0 || port > 65535) return false;
    while (!host.empty() && host.back() == ' ') host.pop_back();
    while (!host.empty() && host.front() == ' ') host.erase(host.begin());
    return resolve(host.c_str(), uint16_t(port), out);
}

OpenedRoom host_on_port(uint16_t port, LobbyOptions options) {
    OpenedRoom out;
    UdpSocket sock;
    if (!sock.open(port)) {
        out.why = "Port " + std::to_string(port) + " can't be opened: another program may be using it.";
        return out;
    }
    // the router is asked (UPnP) while STUN is
    std::string upnp_why;
    std::thread upnp;
    if (upnp_enabled()) {
        upnp = std::thread([&] { out.forward = PortForward::open(port, upnp_why); });
    }
    uint32_t ip = public_ip(sock);
    if (upnp.joinable()) upnp.join();
    if (!ip && out.forward && !out.forward->behind_another_router()) ip = out.forward->external_ip();
    say_where(out, port, ip, local_ip_toward(Addr{0x08080808u, 53}));
    out.router = router_line(port, out.forward.get(), upnp_why);
    out.lobby = Lobby::host(std::move(sock), std::move(options));
    if (!out.lobby) out.forward.reset();
    return out;
}

OpenedRoom join_address(const std::string& address, LobbyOptions options) {
    OpenedRoom out;
    Addr host;
    if (!parse_host(address, host)) {
        out.why = "\"" + address + "\" isn't an address: it is the host's address and port, like 203.0.113.5:7100.";
        return out;
    }
    out.lobby = Lobby::join(host, std::move(options), out.why);
    return out;
}

struct RoomOpener::Job {
    std::mutex m;
    bool done = false;
    OpenedRoom room;
};

void RoomOpener::start(std::function<OpenedRoom()> open) {
    job = std::make_shared<Job>();
    // The thread holds the job too: dropped here, its room goes with it once the opening is over.
    std::thread([j = job, open = std::move(open)] {
        OpenedRoom room = open();
        std::lock_guard<std::mutex> lock(j->m);
        j->room = std::move(room);
        j->done = true;
    }).detach();
}

bool RoomOpener::take(OpenedRoom& out) {
    if (!job) return false;
    {
        std::lock_guard<std::mutex> lock(job->m);
        if (!job->done) return false;
        out = std::move(job->room);
    }
    job.reset();
    return true;
}

}  // namespace netplay
