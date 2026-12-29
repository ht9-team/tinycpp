#!/bin/bash
set -euo pipefail
bin=$PWD/build/config/tcpp-config
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
test "$("$bin" --version)" = "$("$bin" --verison)"
"$bin" -h | grep -q -- '--pull'
"$bin" a --themes >themes
test "$(sort -u themes | wc -l)" -eq 16
while read -r t; do
    "$bin" a --theme "$t"
    "$bin" a --export settings.json
    "$bin" b --import settings.json
    cmp a b
done <themes
cp a before
"$bin" a --debug-log on
"$bin" a --rollback
cmp a before
for text in '{}' '{"schemaVersion":2}' '{"theme":"bad"}' '{"theme":"x","theme":"y"}' \
 '{"schemaVersion":1,"theme":"dark","diagnostics":{"color":false,"debug":false},"password":"secret"}'; do
    echo "$text" >broken
    if "$bin" a --import broken; then exit 1; fi
    cmp a before
done
head -c 4097 /dev/zero >oversize
if "$bin" a --import oversize; then exit 1; fi
if "$bin" a --push http://example.invalid/config; then exit 1; fi
cmp a before
echo 'All palettes, import, export, rollback and rejection OK'
