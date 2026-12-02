"""Inspect the SDK payload layout and imports before allowing packaging."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("payload", type=Path, nargs="+")
parser.add_argument("--readelf", default=os.environ.get("READELF", "readelf"))
args = parser.parse_args()

for path in args.payload:
    data = path.read_bytes()
    assert data[:7] == b"\x7fELF\x02\x01\x01", f"{path}: expected ELF64 little-endian"
    kind, machine, _, entry, table = struct.unpack_from("<HHIQQ", data, 16)
    ph_size, ph_count = struct.unpack_from("<HH", data, 54)
    assert kind == 3 and machine == 62 and ph_size == 56 and ph_count, path
    assert table + ph_count * ph_size <= len(data), path
    headers = [struct.unpack_from("<IIQQQQQQ", data, table + i * ph_size) for i in range(ph_count)]
    loads = [h for h in headers if h[0] == 1]
    assert loads and all(h[7] >= 0x4000 and h[2] + h[5] <= len(data) for h in loads), path
    assert any(h[1] & 1 and h[3] <= entry < h[3] + h[6] for h in loads), path
    assert all(h[0] != 3 for h in headers), f"{path}: unexpected program interpreter"
    dump = subprocess.check_output([args.readelf, "-d", path], text=True)
    assert re.search(r"\(FLAGS_1\).*\bPIE\b", dump), path
    libs = set(re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", dump))
    stems = {Path(lib).stem for lib in libs}
    assert {"libSceNet", "libSceLibcInternal"} <= stems, (path, libs)
    assert stems & {"libkernel", "libkernel_web", "libkernel_sys"}, (path, libs)
    assert all(lib.endswith(".sprx") and lib.startswith(("libSce", "libkernel")) for lib in libs), (path, libs)
    print(f"{path}: x86-64 PIE, PS5 SDK segments and imports ({', '.join(sorted(libs))})")
