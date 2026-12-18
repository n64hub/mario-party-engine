"""A STUN server of the least kind, for tools/netplay/test_punch.sh: answers each Binding request (RFC 5389 §7.3.1) with
the address it came from in an XOR-MAPPED-ADDRESS, IPv4 only, and nothing else. Stands in for the public STUN servers
the hole punch asks (src/netplay/punch.cpp), on the emulated internet.

    python3 -I stun_server.py <address> [<port>]      (port 3478 when left out)
"""
import socket
import struct
import sys

COOKIE = 0x2112A442


def answer(req, addr):
    if len(req) < 20:
        return None
    mtype, length, cookie = struct.unpack("!HHI", req[:8])
    if mtype != 0x0001 or cookie != COOKIE or len(req) != 20 + length:
        return None
    ip = struct.unpack("!I", socket.inet_aton(addr[0]))[0]
    attr = struct.pack("!HHBBHI", 0x0020, 8, 0, 0x01, addr[1] ^ (COOKIE >> 16), ip ^ COOKIE)
    return struct.pack("!HHI", 0x0101, len(attr), COOKIE) + req[8:20] + attr


def main():
    host = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 3478
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((host, port))
    print(f"stun_server: {host}:{port}", flush=True)
    while True:
        req, addr = s.recvfrom(2048)
        resp = answer(req, addr)
        if resp:
            s.sendto(resp, addr)


if __name__ == "__main__":
    main()
