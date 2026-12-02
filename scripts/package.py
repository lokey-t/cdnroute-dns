import hashlib
from pathlib import Path
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
DEPS = ROOT / ".deps"
payloads = [DIST / "cdnroute-dns.elf"]
subprocess.run([sys.executable, ROOT / "scripts/verify_elf.py", *payloads], check=True)
elf = payloads[0].read_bytes()
root = b"/data/cdnroute-dns"
for suffix in (b"/dns.ini\0", b"/dns.log\0", b"/optimizer\0"):
    if root + suffix not in elf:
        raise SystemExit(f"Missing isolated runtime path: {root + suffix!r}")
if b"/data/nanodns\0" in elf or b"/data/nanodns/" in elf:
    raise SystemExit("CDNRoute DNS must not use the upstream nanoDNS directory")
ca = DEPS / "network-ps5/cacert.pem"
if hashlib.sha256(ca.read_bytes()).hexdigest() != "a41b5d356aea97a529fe27e0f7316d2f9d946d75927476cf9cf1b90637d00505":
    raise SystemExit("Unexpected CA bundle")
zip_path = DIST / "cdnroute-dns.zip"
with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for path in payloads:
        archive.write(path, path.name)
    archive.write(ca, "licenses/mozilla-ca-extract.pem")
    for name in ("README.md", "README_CN.md", "RELEASE_NOTES.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "TEST_REPORT.md"):
        archive.write(ROOT / name, name)
    archive.write(ROOT / "third_party/cjson/LICENSE", "licenses/cJSON.txt")
    archive.write(DEPS / "curl-8.22.0/COPYING", "licenses/curl.txt")
    archive.write(DEPS / "mbedtls-3.6.7/LICENSE", "licenses/MbedTLS.txt")
    for path in (ROOT / "web").iterdir():
        archive.write(path, "web/" + path.name)
with zipfile.ZipFile(zip_path) as archive:
    if archive.testzip():
        raise SystemExit("ZIP integrity check failed")
(DIST / "SHA256SUMS").write_bytes("".join(
    f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n"
    for path in [*payloads, zip_path]
).encode("ascii"))
