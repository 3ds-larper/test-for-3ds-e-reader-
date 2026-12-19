#!/bin/sh
# Builds and runs the desktop test harness. Usage: tools/run_host_test.sh <testdata dir> [out dir]
set -e
cd "$(dirname "$0")/.."
OUT=${2:-/tmp/mr_shots}; mkdir -p "$OUT"
gcc -std=gnu11 -O1 -g -Wall -fsanitize=address,undefined -o /tmp/mr_host_test \
    tools/host_test.c source/gfx.c source/scale.c source/book.c source/settings.c \
    source/reader.c source/browser.c source/stb_impl.c -lm
rm -rf /tmp/mrtest/data
TESTDIR="$1" OUTDIR="$OUT" /tmp/mr_host_test
