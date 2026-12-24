#!/bin/sh
# PC tests, no board needed: cyd/hosttest/run.sh [<expected 0-3> <firmware file> ...]
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
g++ -std=c++17 -w -I"$here/stubs" "$here/test.cpp" "$here/../src/shot.cpp" "$here/../src/settings.cpp" -o "$out/t"
"$out/t" "$@"
