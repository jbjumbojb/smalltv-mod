# bitcoin_sim — the Bitcoin mode, simulated on a PC

Runs the firmware's real `BitcoinMode.cpp`, calculations and quote table with
Arduino_GFX's drawing core and in-memory canvas. The panel is a 240×240
framebuffer (`tools/rain_sim/sim_gfx.cpp`). Feed values are fixtures and time is
virtual; `sim_client.cpp` only supplies the cache, while the native tests in
`tests/bitcoin/` exercise the real HTTP client and parsers.

```
python3 tools/bitcoin_sim/simulate.py --out /tmp/bitcoin-sim
python3 tools/bitcoin_sim/simulate.py --currency USD --out /tmp/bitcoin-sim-usd
```

Options: `--rotate SEC` (3–300, default 3) and `--speed N` (GIF speed-up,
default 4). Build any firmware environment first if `.pio/libdeps` is empty.
Python 3, Pillow and a C++17 compiler are required.

The scenario covers blockclock/halving, THB and USD prices with sats per fiat,
fees/hashrate/difficulty, two quote pages, automatic rotation, a seven-digit
block height, a stale price after HTTP 429, and empty/loading states.

Output: `screens/NNNN.png` (2×), `screens/timeline.csv`, `screens.gif` and
`contact.png` (all screens in one sheet).

Not simulated: TLS/WiFi, panel colour gains, heap limits, physical buttons or
the web UI. Those remain native-test, build and on-hardware concerns.
