#!/bin/sh
# Builds and runs the tests on this computer. Needs only g++, no board.
set -e

cd "$(dirname "$0")"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

# ESP-IDF 5 (core 3.x and later) and ESP-IDF 4.4 (core 2.x).
for version in "5,0,0" "4,4,7"; do
  echo "== ESP-IDF $version"
  g++ -std=c++11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    "-DESP_IDF_VERSION=ESP_IDF_VERSION_VAL($version)" \
    -Imocks -I../../src \
    test_protocol.cpp ../../src/ESPNowProtocol.cpp -o "$out/test"
  "$out/test"
done
