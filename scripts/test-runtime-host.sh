#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later

# Firmware-free socket ABI and display-backpressure regressions, on arm64 Linux
# (or Android with a native compiler). Does not stop a running iOS system.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/runtime-tests
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -Werror \
  tests/host/guest-errors.cpp kernel/guest_errors.cpp kernel/log.cpp -o build/runtime-tests/guest-errors
build/runtime-tests/guest-errors
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
  tests/host/nettest.cpp kernel/bsd_net.cpp kernel/darwin.cpp kernel/log.cpp -pthread \
  -Wl,--gc-sections -o build/runtime-tests/nettest
build/runtime-tests/nettest
"${CC:-cc}" -std=c11 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra -Werror \
  tests/host/display-send.c -o build/runtime-tests/display-send
build/runtime-tests/display-send
echo 'done: display replies recover from backpressure'
javac --release 8 -d build/runtime-tests/java app/src/dev/idroid/panel/PanelLink.java \
  tests/host/java/dev/idroid/panel/DisplayLink.java tests/host/java/dev/idroid/panel/PanelLinkTest.java
java -cp build/runtime-tests/java dev.idroid.panel.PanelLinkTest
