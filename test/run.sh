#!/bin/sh
# Host-side tests. No hardware, no toolchain beyond a C++ compiler and the
# ArduinoJson headers (header-only). Override ARDUINOJSON_SRC if the library
# is not in the default Arduino sketchbook location.
set -e
cd "$(dirname "$0")"
ARDUINOJSON_SRC="${ARDUINOJSON_SRC:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}"
c++ -std=c++17 -Wall -Wextra -I. -I"$ARDUINOJSON_SRC" -o /tmp/propmqtt_test \
    test_propmqtt.cpp ../src/PropWriter.cpp
/tmp/propmqtt_test
