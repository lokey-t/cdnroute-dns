import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
output = Path(sys.argv[1])
assets = (
    ("/", "index.html", "text/html; charset=utf-8"),
    ("/app.css", "app.css", "text/css; charset=utf-8"),
    ("/app.js", "app.js", "text/javascript; charset=utf-8"),
)
lines = ["/* Generated from web/ by scripts/embed_web.py. */"]
for i, (_, name, _) in enumerate(assets):
    body = (root / "web" / name).read_bytes()
    lines.append(f"static const unsigned char asset_{i}[] = {{")
    for start in range(0, len(body), 20):
        lines.append("    " + ", ".join(map(str, body[start:start + 20])) + ",")
    lines.append("};")
lines.append("static const struct { const char *path, *type; const unsigned char *data; size_t size; } web_assets[] = {")
for i, (path, _, mime) in enumerate(assets):
    lines.append(f'    {{"{path}", "{mime}", asset_{i}, sizeof(asset_{i})}},')
lines.append("};")
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text("\n".join(lines) + "\n", encoding="ascii")
