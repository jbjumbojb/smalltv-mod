#!/usr/bin/env python3
"""Render the real SmallTV Bitcoin mode on a PC.

    python3 tools/bitcoin_sim/simulate.py --out /tmp/bitcoin-sim
    python3 tools/bitcoin_sim/simulate.py --currency USD --out /tmp/bitcoin-sim-usd

The firmware's BitcoinMode, math, quote table and Arduino_GFX draw the frames.
Feed values and time are simulated; the native tests exercise the real client.
Outputs: screens/*.png, screens.gif, contact.png and screens/timeline.csv.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
RAIN_SIM = os.path.join(ROOT, "tools", "rain_sim")


def find_lib(name):
    hits = sorted(glob.glob(os.path.join(ROOT, ".pio", "libdeps", "*", name)))
    if not hits:
        sys.exit("%s not found under .pio/libdeps: build a firmware env first" % name)
    return hits[0]


def build(out):
    gfx = os.path.join(find_lib("GFX Library for Arduino"), "src")
    json_inc = os.path.join(find_lib("ArduinoJson"), "src")
    exe = os.path.join(out, "sim")
    src = [os.path.join(HERE, "sim.cpp"), os.path.join(HERE, "sim_client.cpp"),
           os.path.join(RAIN_SIM, "sim_gfx.cpp"),
           os.path.join(ROOT, "src/features/bitcoin/BitcoinMode.cpp"),
           os.path.join(ROOT, "src/features/bitcoin/BitcoinMath.cpp"),
           os.path.join(ROOT, "src/features/bitcoin/BitcoinQuotes.cpp"),
           os.path.join(ROOT, "src/Settings.cpp"),
           os.path.join(gfx, "Arduino_GFX.cpp"), os.path.join(gfx, "Arduino_G.cpp"),
           os.path.join(gfx, "canvas/Arduino_Canvas.cpp")]
    cmd = ["g++", "-std=c++17", "-O2", "-w",
           "-DSMALLTV_ESP8266", "-DARDUINOJSON_USE_DOUBLE=0",
           "-DARDUINOJSON_ENABLE_ARDUINO_STRING=1", "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=1",
           "-include", os.path.join(ROOT, "tests/rain/shim/rain_host.h"),
           "-include", os.path.join(ROOT, "tests/fuzz/shim/progmem.h"),
           "-I" + os.path.join(RAIN_SIM, "shim"),
           "-I" + os.path.join(ROOT, "tests/rain/shim"),
           "-I" + os.path.join(ROOT, "tests/fuzz/shim"),
           "-I" + os.path.join(ROOT, "src"),
           "-I" + os.path.join(ROOT, "src/features/bitcoin"),
           "-I" + gfx, "-I" + json_inc,
           *src, "-o", exe]
    subprocess.run(cmd, check=True)
    return exe


def to_image(path):
    from PIL import Image
    raw = open(path, "rb").read()
    px = bytearray()
    for i in range(0, len(raw), 2):
        v = raw[i] | raw[i + 1] << 8
        r, g, b = v >> 11, (v >> 5) & 63, v & 31
        px += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
    return Image.frombytes("RGB", (240, 240), bytes(px))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="output directory (emptied first)")
    ap.add_argument("--currency", choices=("THB", "USD"), default="THB")
    ap.add_argument("--rotate", type=int, default=3, help="seconds per page (3-300), default 3")
    ap.add_argument("--speed", type=float, default=4.0, help="GIF speed-up, default 4")
    a = ap.parse_args()
    if not 3 <= a.rotate <= 300:
        ap.error("--rotate must be 3-300")
    from PIL import Image, ImageDraw  # noqa: F401 (fail early if Pillow is missing)

    shutil.rmtree(a.out, ignore_errors=True)
    os.makedirs(a.out)
    exe = build(a.out)
    screens = os.path.join(a.out, "screens")
    os.makedirs(screens)
    subprocess.run([exe, screens, a.currency, str(a.rotate)], check=True)

    rows = [line.split(",", 2) for line in open(os.path.join(screens, "timeline.csv")).read().splitlines()]
    expected = ["blockclock", "price THB" if a.currency == "THB" else "price USD",
                "network", "Satoshi quote 1", "auto rotation", "price again",
                "network again", "Satoshi quote 2", "seven-digit block height",
                "price USD" if a.currency == "THB" else "price THB",
                "stale price after 429", "loading blockclock", "loading price",
                "loading network", "offline quote"]
    labels = [row[2] for row in rows]
    if labels != expected:
        sys.exit("unexpected screen sequence: %r" % (labels,))
    if int(rows[4][1]) - int(rows[3][1]) < a.rotate * 1000:
        sys.exit("automatic rotation happened before the configured visible dwell")
    imgs = []
    for idx, ms, label in rows:
        im = to_image(os.path.join(screens, "%04d.rgb565" % int(idx))).resize((480, 480), 0)
        im.save(os.path.join(screens, "%04d.png" % int(idx)))
        imgs.append((int(ms), label, im))
    if not imgs:
        sys.exit("simulator produced no screens")
    durations = [max(20, int((imgs[i + 1][0] - imgs[i][0]) / a.speed)) for i in range(len(imgs) - 1)] + [1500]
    imgs[0][2].save(os.path.join(a.out, "screens.gif"), save_all=True,
                    append_images=[im[2] for im in imgs[1:]], duration=durations, loop=0)

    cols = 4
    sheet = Image.new("RGB", (cols * 250, ((len(imgs) + cols - 1) // cols) * 272), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    for n, (ms, label, im) in enumerate(imgs):
        x, y = (n % cols) * 250 + 5, (n // cols) * 272 + 5
        sheet.paste(im.resize((240, 240), 0), (x, y))
        dr.text((x, y + 244), "%6.1f s  %s" % (ms / 1000.0, label), fill=(230, 230, 230))
    sheet.save(os.path.join(a.out, "contact.png"))
    print("screens: %d -> %s/screens/*.png, screens.gif, contact.png" % (len(imgs), a.out))


if __name__ == "__main__":
    main()
