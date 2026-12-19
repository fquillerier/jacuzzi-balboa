"""Generate src/webui.h from web/appareil.html, assembled with the common page of esp32-socle (5.5.0).

The socle is taken at the commit pinned in platformio.ini (cloned once into .pio/socle-<sha>).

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

def c_array(name, data):
    rows = [", ".join("0x%02x" % b for b in data[i:i + 20]) for i in range(0, len(data), 20)]
    return "const uint8_t %s[] PROGMEM = {\n  %s\n};\n" % (name, ",\n  ".join(rows))


def socle_web():
    import re, subprocess
    ini = open(os.path.join(ROOT, "platformio.ini"), encoding="utf-8").read()
    sha = re.search(r"esp32-socle\.git#([0-9a-f]+)", ini).group(1)
    local = os.environ.get("SOCLE_DIR")  # développement : un esp32-socle déjà présent
    if local:
        return os.path.join(local, "web"), os.path.join(local, "outils")
    d = os.path.join(ROOT, ".pio", "socle-" + sha[:12])
    if not os.path.exists(os.path.join(d, "web", "socle.html")):
        subprocess.check_call(["git", "clone", "-q", "https://github.com/fquillerier/esp32-socle.git", d])
        subprocess.check_call(["git", "-C", d, "checkout", "-q", sha])
    return os.path.join(d, "web"), os.path.join(d, "outils")


def assembled_html():
    import importlib.util
    web, outils = socle_web()
    spec = importlib.util.spec_from_file_location("assembler", os.path.join(outils, "assembler.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m.assembler(web, os.path.join(ROOT, "web", "appareil.html"), "Spa")


def generate(src_name, dst_name):
    """One header per page: webui.h (full app) and webui_light.h (4.2: backup page of the light firmware).
    Both define the same symbols; sensor.cpp includes one of them (LIGHT_UI)."""
    src = os.path.join(ROOT, "web", src_name)
    dst = os.path.join(ROOT, "src", dst_name)
    html = assembled_html()
    # The page is stored gzip-compressed (served with Content-Encoding: gzip): about 3 times smaller, so the
    # ESP32 spends about 3 times less time sending it. mtime=0 keeps the output identical from one build to the next.
    raw = html.encode("utf-8")
    gz = gzip.compress(raw, compresslevel=9, mtime=0)
    etag = hashlib.sha1(raw).hexdigest()[:16]
    out = (
        "// GENERATED from web/%s and web/icon-*.png by web/gen_webui.py - do not edit\n"
        "// %s: %d bytes, stored gzip-compressed: %d bytes\n"
        "#pragma once\n"
        "#include <pgmspace.h>\n"
        '#define INDEX_ETAG "\\"%s\\""\n' % (src_name, src_name, len(raw), len(gz), etag)
    )
    out += c_array("INDEX_HTML_GZ", gz)
    for size in (180, 192, 512):
        with open(os.path.join(ROOT, "web", "icon-%d.png" % size), "rb") as f:
            out += c_array("ICON_%d_PNG" % size, f.read())
    old = None
    if os.path.exists(dst):
        with open(dst, "r", encoding="utf-8") as f:
            old = f.read()
    if old != out:
        with open(dst, "w", encoding="utf-8") as f:
            f.write(out)
        print("%s regenerated" % dst_name)


generate("appareil.html", "webui.h")
