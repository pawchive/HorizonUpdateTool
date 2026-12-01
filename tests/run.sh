#!/bin/sh
# Host-side tests (no console needed).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT HUP INT TERM
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -I"$root/tests/host/fake" -I"$root/source" \
    "$root/source/core/records.cpp" "$root/tests/host/fake_ns_session.cpp" "$root/tests/host/test_records.cpp" -o "$out/records"
"$out/records"
