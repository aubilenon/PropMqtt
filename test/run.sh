#!/bin/sh
# Host-side tests. No hardware, no toolchain beyond a C++ compiler.
set -e
cd "$(dirname "$0")"
c++ -std=c++17 -Wall -Wextra -I. -o /tmp/propmqtt_test \
    test_propmqtt.cpp ../src/PropWriter.cpp
/tmp/propmqtt_test
