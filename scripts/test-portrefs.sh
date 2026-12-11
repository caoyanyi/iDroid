#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later

# scripts/build.sh must have configured the Android build first. This test has its
# own in-memory IPC arena and does not stop iOS or touch the installed firmware.
set -eu
cd "$(dirname "$0")/.."
cmake --build build/android --target portrefs
adb push build/android/portrefs /data/local/tmp/idroid-portrefs
adb shell /data/local/tmp/idroid-portrefs
