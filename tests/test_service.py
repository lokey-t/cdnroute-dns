from contextlib import ExitStack
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time

APP = Path(sys.argv[1]).resolve()
UNIT = Path(sys.argv[2]).resolve()

NEW_HOSTS = ("store.steampowered.com", "api.steampowered.com", "cdn.cloudflare.steamstatic.com", "github.com")

class Sample(BaseHTTPRequestHandler):
    def do_POST(self):
        assert self.path == "/dns-query"
        assert self.headers["Content-Type"] == "application/dns-message"
        assert self.headers["Accept"] == "application/dns-message"
        query = self.rfile.read(int(self.headers["Content-Length"]))
        assert query[:12] == bytes.fromhex("000001000001000000000000")
        assert query[12:-4] == b"\x03api\x0csteampowered\x03com\0"
        reply = b"\0\0\x81\x80\0\1\0\1\0\0\0\0" + query[12:-4]
        reply += bytes.fromhex("00010001c00c000100010000003c000401020304")
        self.send_response(200)
        self.send_header("Content-Type", "application/dns-message")
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)

    def do_GET(self):
        host = self.headers["Host"].split(":", 1)[0]
        if host in NEW_HOSTS[:2]:
            assert "Range" not in self.headers
            if host == NEW_HOSTS[0]:
                assert self.path == "/api/appdetails?appids=620&l=english"
                body = b'{"620":{"success":true,"data":{"steam_appid":620}}}'
            else:
                assert self.path == "/IContentServerDirectoryService/GetServersForSteamPipe/v1/?cell_id=0&format=json"
                body = b'{"response":{"servers":[]}}'
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        assert self.headers["Range"] == "bytes=0-32767"
        if host == "localhost":
            assert self.path == "/depot/228983/chunk/664e2e318c697aa4f47e4bf517c0b9d682fb43d8"
            prefix = bytes.fromhex("DBBC08C63F0ABC0A17551D9A20D5F0C4")
            media_type = "application/x-steam-chunk"
        elif host == "raw.githubusercontent.com":
            assert self.path.endswith("/unicodetools/data/ucd/16.0.0/UnicodeData.txt")
            prefix, media_type = b"0000;<control>;C", "text/plain; charset=utf-8"
        elif host == "codeload.github.com":
            assert self.path.startswith("/ps5-payload-dev/sdk/zip/")
            prefix, media_type = b"PK\x03\x04", "application/zip"
        elif host == NEW_HOSTS[2]:
            assert self.path == "/steam/apps/620/library_hero.jpg"
            prefix, media_type = b"\xff\xd8\xff", "image/jpeg"
        elif host == NEW_HOSTS[3]:
            assert self.path == "/leolobato/playden-ps5"
            prefix, media_type = b"\n\n<!DOCTYPE html>", "text/html; charset=utf-8"
        else:
            assert host == "release-assets.githubusercontent.com"
            assert self.path == "/github-production-release-asset/test?sig=fixture"
            prefix, media_type = b"PK\x03\x04", "application/octet-stream"
        body = prefix + b"z" * (32768 - len(prefix))
        self.send_response(206)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Content-Range", "bytes 0-32767/*" if host == "github.com" else "bytes 0-32767/1048832")
        self.send_header("Content-Type", media_type)
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass

def tls_test(folder):
    cert, key = folder / "cert.pem", folder / "key.pem"
    names_with_cert = ("localhost", "raw.githubusercontent.com", "codeload.github.com",
                       "release-assets.githubusercontent.com", *NEW_HOSTS)
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                    "-keyout", key, "-out", cert, "-subj", "/CN=localhost",
                    "-addext", "subjectAltName=" + ",".join("DNS:" + n for n in names_with_cert)],
                   check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    names = []
    context.set_servername_callback(lambda sock, name, ctx: names.append(name))
    class ConcurrentTLS(ThreadingHTTPServer):
        request_queue_size = 32

        def process_request_thread(self, request, address):
            try:
                request = context.wrap_socket(request, server_side=True)
            except (ssl.SSLError, ConnectionError):
                request.close()
                return
            super().process_request_thread(request, address)

        def handle_error(self, request, address):
            if not isinstance(sys.exc_info()[1], ConnectionError):
                super().handle_error(request, address)

    with ConcurrentTLS(("127.0.0.1", 0), Sample) as server, socket.socket() as stalled:
        stalled.bind(("127.0.0.1", 0))
        stalled.listen(16)
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            subprocess.run([UNIT, str(server.server_port), str(stalled.getsockname()[1])],
                           env={**os.environ, "OPT_TEST_CA": str(cert)}, check=True, timeout=20)
            for name in (*names_with_cert, "wrong.example"):
                assert names.count(name) == (10 if name == "localhost" else 8)
        finally:
            server.shutdown()
            worker.join()

def management_test(folder):
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]
    config = {"web_bind": "127.0.0.1", "web_port": port, "upstream_dns": ["127.0.0.253"],
              "automatic": False, "notifications": False, "steam": True, "steam_doh": False,
              "github": False, "playden": False, "cell_ids": [0],
              "sample_bytes": 32768, "budget_bytes": 131072}
    (folder / "config.json").write_text(json.dumps(config))
    process = subprocess.Popen([APP, folder])

    def request(method, path, token=None, data=None, headers=None):
        h = dict(headers or {})
        if token:
            h["Authorization"] = f"Bearer {token}"
        if data is not None:
            h["Content-Type"] = "application/json"
            data = json.dumps(data)
        with ExitStack() as stack:
            conn = HTTPConnection("127.0.0.1", port, timeout=3)
            stack.callback(conn.close)
            conn.request(method, path, body=data, headers=h)
            response = conn.getresponse()
            return response.status, response.read()

    try:
        for _ in range(80):
            try:
                if request("GET", "/")[0] == 200:
                    break
            except OSError:
                pass
            time.sleep(.05)
        else:
            raise AssertionError("Web service did not start")
        token = (folder / "access-token.txt").read_text()
        assert len(token) == 64
        assert request("GET", "/app.js")[0] == 200
        assert request("GET", "/app.css")[0] == 200
        assert request("GET", "/api/status")[0] == 403
        assert request("POST", "/api/config", "f" * 64, {"automatic": True})[0] == 403
        assert request("POST", "/api/config", token, {}, {"Origin": "http://example.org"})[0] == 403
        assert request("POST", "/api/config", token, {"interval_s": -1})[0] == 400
        assert request("POST", "/api/config", token, {"playden": "yes"})[0] == 400
        assert request("POST", "/api/config", token, {"steam_doh": "yes"})[0] == 400
        assert json.loads(request("GET", "/api/status", token)[1])["playden"] is False
        assert request("POST", "/api/config", token, {"interval_s": 600})[0] == 200
        assert json.loads(request("GET", "/api/status", token)[1])["interval_s"] == 600
        assert request("POST", "/api/select", token, {"host": "unverified.test", "ip": "1.1.1.1"})[0] == 400
        assert request("POST", "/api/start", token, {})[0] == 200
        for _ in range(80):
            if json.loads(request("GET", "/api/history", token)[1]):
                break
            time.sleep(.1)
        else:
            raise AssertionError("Scan with failed DNS did not complete")
        state = json.loads(request("GET", "/api/status", token)[1])
        assert state["nodes"] == [] and state["active"] == []
        assert request("POST", "/api/stop", token, {})[0] == 200
        assert json.loads(request("GET", "/api/status", token)[1])["paused"]
        assert request("POST", "/api/config", token, {"steam_doh": True})[0] == 200
        assert json.loads(request("GET", "/api/status", token)[1])["steam_doh"] is True
        assert request("POST", "/api/restore", token, {})[0] == 200
        assert json.loads(request("GET", "/api/status", token)[1])["steam_doh"] is False
        assert (folder / "active.rules").read_text() == ""
        assert json.loads(request("GET", "/api/history", token)[1])
        assert b"Management action" in request("GET", "/api/log", token)[1]
        duplicate = subprocess.run([APP, folder], capture_output=True, timeout=4)
        assert duplicate.returncode == 2
        assert request("POST", "/api/shutdown", token, {})[0] == 200
        assert process.wait(timeout=8) == 0
        assert (folder / "active.rules").read_text() == ""
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=8)

with tempfile.TemporaryDirectory() as temporary:
    folder = Path(temporary)
    tls_test(folder)
    management_test(folder)
print("Web, token, backup/restore, DNS failure, and singleton integration passed.")
