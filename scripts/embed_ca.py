"""Embed the pinned Mozilla roots as a NUL-terminated PEM buffer."""
import hashlib
from pathlib import Path
import sys

source, output = map(Path, sys.argv[1:])
pem = source.read_bytes()
if hashlib.sha256(pem).hexdigest() != "a41b5d356aea97a529fe27e0f7316d2f9d946d75927476cf9cf1b90637d00505":
    raise SystemExit("Unexpected CA bundle")
data = pem + b"\0"
output.parent.mkdir(parents=True, exist_ok=True)
with output.open("w", encoding="ascii", newline="\n") as header:
    header.write("static unsigned char trusted_ca[] = {\n")
    for start in range(0, len(data), 24):
        header.write("    " + ", ".join(map(str, data[start:start + 24])) + ",\n")
    header.write("};\n")
