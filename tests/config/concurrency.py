"""Interleave real Apache DAV requests at the GET/PUT boundary on the CI runner."""
import http.client
import http.server
from pathlib import Path
import ssl
import subprocess
import sys
import threading

tls = ssl.create_default_context(cafile="ca.pem")
mode = "normal"
writes = []
reads = 0

class Relay(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass  # Do not log request headers.

    def forward(self, method, data=None, condition=None):
        client = http.client.HTTPSConnection("localhost", 9443, context=tls, timeout=5)
        try:
            headers = {"Authorization": self.headers["Authorization"]}
            if condition:
                headers["If-Match"] = condition
            client.request(method, "/settings.json", data, headers)
            response = client.getresponse()
            return response.status, response.getheader("ETag"), response.read()
        finally:
            client.close()

    def reply(self, code, tag, body):
        self.send_response(code)
        if tag:
            self.send_header("ETag", tag)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        global reads
        reads += 1
        code, tag, body = self.forward("GET")
        if mode == "weak":
            tag = 'W/"unstable"'
        if mode == "malformed":
            body = b'{"schemaVersion":2}'
        self.reply(code, tag, body)

    def do_PUT(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        condition = self.headers["If-Match"]
        assert condition and condition.startswith('"')
        if mode == "race":
            # A second writer updates exactly the version the client just saw.
            status, _, _ = self.forward("PUT", Path("winner").read_bytes(), condition)
            assert status in (200, 204), status
        response = self.forward("PUT", data, condition)
        writes.append(response[0])
        if mode == "lost-reply":
            self.close_connection = True
            return
        self.reply(*response)

server = http.server.HTTPServer(("127.0.0.1", 0), Relay)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain("ca.pem", "server.key")
server.socket = context.wrap_socket(server.socket, server_side=True)
url = "https://localhost:%d/settings.json" % server.server_port

def config(*args, expected=0):
    result = subprocess.run([sys.argv[1], *args], timeout=15)
    assert result.returncode == expected, (args[1], result.returncode)

threading.Thread(target=server.serve_forever, daemon=True).start()
try:
    config("client", "--pull", url)
    config("client", "--theme", "rose")
    config("winner", "--theme", "midnight")
    local = Path("client").read_bytes()
    meta = Path("client.dav").read_bytes()
    mode = "race"
    config("client", "--push", url, expected=3)
    assert writes == [412], writes
    assert Path("client.remote").read_bytes() == Path("winner").read_bytes()
    mode = "weak"
    reads = 0
    config("client", "--push", url, expected=2)
    assert reads == 2 and writes == [412]
    mode = "malformed"
    config("client", "--pull", url, expected=2)
    assert Path("client").read_bytes() == local
    assert Path("client.dav").read_bytes() == meta
    mode = "normal"
    config("client", "--pull", url)
    config("client", "--theme", "teal")
    mode = "lost-reply"
    config("client", "--push", url, expected=1)
    assert len(writes) == 2 and writes[1] in (200, 204), writes
    mode = "normal"
    config("client", "--push", url)
    assert len(writes) == 2, writes
    config("other", "--pull", url)
    assert Path("client").read_bytes() == Path("other").read_bytes()
    print("Apache 412, weak validators, invalid JSON and lost PUT acknowledgement OK")
finally:
    server.shutdown()
    server.server_close()
