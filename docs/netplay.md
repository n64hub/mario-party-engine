# Online play

## Joining without port forwarding

Two players behind home routers reach each other with a hole punch (`src/netplay/punch.h`, `stun.h`, `udp.h`), written
from scratch for this engine from the standard technique: RFC 5389 (STUN) for each side's public address, RFC 8445's
connectivity checks for the punch itself. No other project's punch code was read or copied.

1. **Gather.** Each player opens one UDP socket and asks STUN servers which public address and port it leaves its
   router from. Two servers' answers tell whether the router keeps one port for every destination (most home routers:
   the punch works) or gives each destination its own (a symmetric NAT: it cannot). The socket's LAN address is added,
   for two players in the same home.
2. **Swap.** The two exchange one line each, `mpp1 <nonce> <nat> <address:port>...`, through the room's mailbox. The
   nonce is random per attempt; a probe carrying both sides' nonces is the only thing the punch takes as the peer's.
3. **Punch.** Both send 22-byte probes (starting `MPHP`) to every address of the other's every 50 ms. A probe out
   through a router opens it for answers from that address, so once both have sent, probes get through both ways. A
   side is done when the other says it heard it; the socket is then connected to the address the peer's probes came
   from and handed to the netplay core. The core passes each datagram to `punch_answer_late()` first, which answers a
   probe from a peer still punching and tells the core to drop it.
4. **When it fails** (a symmetric NAT, no STUN answer, or nothing through in 10 s), `PunchResult::why` is a sentence for
   the lobby, saying why and that joining falls back to address and port (the host's port forwarded, or opened by
   UPnP).

### Outside services it talks to

| Service | What for | What it sees |
| --- | --- | --- |
| `stun.l.google.com:19302`, `stun1.l.google.com:19302` (Google) | the public address (gather, step 1) | the player's public IP address and port; a 20-byte request with no other data |
| `stun.cloudflare.com:3478` (Cloudflare) | the same, when a Google server does not answer | the same |
| `ntfy.sh` | the room's mailbox (the swap, step 2) | the room's messages, encrypted, and the player's IP address |

Only the first two STUN servers that answer are asked. Nothing else leaves the PC before the players are connected.

### Testing it

`tools/netplay/test_punch.sh` runs players behind emulated home routers: real Linux NAT (iptables MASQUERADE and
conntrack) in network namespaces, with two STUN servers (`tools/netplay/stun_server.py`) on an emulated internet and
`tools/netplay/punch_cli` as each player, a file standing in for the mailbox. It checks that a router takes nothing in
unasked, that the punch gets through two port-keeping routers and carries 100 datagrams each way after, that two players
behind one router find each other by LAN address, and that a symmetric router fails with the lobby's sentence naming
it. It needs root where network namespaces work (a container with `--cap-add NET_ADMIN --cap-add SYS_ADMIN`):

```sh
sudo tools/netplay/test_punch.sh      # from the engine's root
```

`punch_cli selftest` checks the STUN parsing against RFC 5769's sample response, the candidate line, and malformed
input, with no network.
