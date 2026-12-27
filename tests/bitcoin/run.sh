#!/bin/sh
# Native Bitcoin math/parser/scheduler checks and web page wiring.
set -eu
cd "$(dirname "$0")/../.."
JSON_INCLUDE=${JSON_INCLUDE:-.pio/libdeps/smalltv/ArduinoJson/src}
[ -d "$JSON_INCLUDE" ] || JSON_INCLUDE=.pio/libdeps/smalltv_esp32_8mb/ArduinoJson/src
bin=$(mktemp /tmp/smalltv-bitcoin-tests.XXXXXX)
trap 'rm -f "$bin"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -DSMALLTV_ESP8266 -DARDUINOJSON_USE_DOUBLE=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 \
  -DARDUINOJSON_ENABLE_ARDUINO_STREAM=1 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
  -Itests/ticker/shim -Itests/fuzz/shim -Isrc -Isrc/features/bitcoin -I"$JSON_INCLUDE" \
  tests/bitcoin/test_bitcoin.cpp src/Settings.cpp -lm -o "$bin"
"$bin"
c++ -std=c++11 -Wall -Wextra -Werror -g -Isrc -I"$JSON_INCLUDE" \
  tests/bitcoin/test_status.cpp -o "$bin"
"$bin"
node tests/bitcoin/test_webui.js

# Bitcoin's datetime is a clock consumer even when night mode and themes are off.
if grep -q "bitcoinOnScreen" src/Clock.cpp &&
   grep -E "!calendarInUse && !bitcoinOnScreen" src/Clock.cpp >/dev/null; then
  echo "clock wiring: Bitcoin starts SNTP"
else
  echo "FAIL clock wiring: clockReapply does not start SNTP for Bitcoin"; exit 1
fi

echo "bitcoin tests: all passed"
