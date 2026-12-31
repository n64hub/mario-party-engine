"""A home router's UPnP of the least kind, for tools/netplay/test_punch.sh: answers the search (SSDP, UDP 1900) and
says its internet address (GetExternalIPAddress), and refuses to forward a port, as many a router does. The full
stand-in, forwards and all, is src/netplay/test/upnp.cpp's.

    python3 -I upnp_router.py <its address on the home network> <its internet address>
"""
import http.server
import socket
import sys
import threading

SERVICE = "urn:schemas-upnp-org:service:WANIPConnection:1"
HTTP_PORT = 5000


def envelope(inner):
    return ('<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body>'
            f"{inner}</s:Body></s:Envelope>")


def main():
    lan, internet = sys.argv[1:3]

    class Router(http.server.BaseHTTPRequestHandler):
        def reply(self, status, body):
            body = body.encode()
            self.send_response(status)
            self.send_header("Content-Type", "text/xml")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            self.reply(200, "<root><device><friendlyName>Test router</friendlyName><serviceList><service>"
                            f"<serviceType>{SERVICE}</serviceType><controlURL>/control</controlURL>"
                            "</service></serviceList></device></root>")

        def do_POST(self):
            self.rfile.read(int(self.headers.get("Content-Length", 0)))
            if "GetExternalIPAddress" in self.headers.get("SOAPAction", ""):
                self.reply(200, envelope(f'<u:GetExternalIPAddressResponse xmlns:u="{SERVICE}"><NewExternalIPAddress>'
                                         f"{internet}</NewExternalIPAddress></u:GetExternalIPAddressResponse>"))
            else:
                self.reply(500, envelope("<s:Fault><detail><UPnPError><errorCode>606</errorCode></UPnPError></detail>"
                                         "</s:Fault>"))

        def log_message(self, *args):
            pass

    web = http.server.ThreadingHTTPServer((lan, HTTP_PORT), Router)
    threading.Thread(target=web.serve_forever, daemon=True).start()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((lan, 1900))
    print(f"upnp_router: {lan} is {internet}", flush=True)
    while True:
        ask, addr = s.recvfrom(2048)
        if ask.startswith(b"M-SEARCH"):
            s.sendto(("HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
                      f"LOCATION: http://{lan}:{HTTP_PORT}/root.xml\r\n\r\n").encode(), addr)


if __name__ == "__main__":
    main()
