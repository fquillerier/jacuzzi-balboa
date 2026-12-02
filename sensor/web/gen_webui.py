"""Generate src/webui.h from web/index.html.

Runs automatically before every PlatformIO build (extra_scripts in platformio.ini)
and can also be run by hand:  python web/gen_webui.py
"""
import gzip
import hashlib
import os

try:
    Import("env")  # noqa: F821  (only defined when run by PlatformIO)
    ROOT = env.subst("$PROJECT_DIR")  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SRC = os.path.join(ROOT, "web", "index.html")
DST = os.path.join(ROOT, "src", "webui.h")

with open(SRC, "r", encoding="utf-8") as f:
    html = f.read()

def c_array(name, data):
    rows = [", ".join("0x%02x" % b for b in data[i:i + 20]) for i in range(0, len(data), 20)]
    return "const uint8_t %s[] PROGMEM = {\n  %s\n};\n" % (name, ",\n  ".join(rows))


# The page is stored gzip-compressed (served with Content-Encoding: gzip): about 3 times smaller, so the
# ESP32 spends about 3 times less time sending it. mtime=0 keeps the output identical from one build to the next.
raw = html.encode("utf-8")
gz = gzip.compress(raw, compresslevel=9, mtime=0)
etag = '"' + hashlib.sha1(raw).hexdigest()[:16] + '"'

out = (
    "// GENERATED from web/index.html and web/icon-*.png by web/gen_webui.py - do not edit\n"
    "// index.html: %d bytes, stored gzip-compressed: %d bytes\n"
    "#pragma once\n"
    "#include <pgmspace.h>\n"
    '#define INDEX_ETAG "\\"%s\\""\n' % (len(raw), len(gz), etag.strip('"'))
)
out += c_array("INDEX_HTML_GZ", gz)

for size in (180, 192, 512):
    with open(os.path.join(ROOT, "web", "icon-%d.png" % size), "rb") as f:
        data = f.read()
    out += c_array("ICON_%d_PNG" % size, data)

old = None
if os.path.exists(DST):
    with open(DST, "r", encoding="utf-8") as f:
        old = f.read()
if old != out:
    with open(DST, "w", encoding="utf-8") as f:
        f.write(out)
    print("webui.h regenerated")
