#!/bin/sh
set -eu
first=$1
second=$2
for file in "$first"/*.o "$first/tcpp"; do
    other="$second/${file##*/}"
    if ! cmp "$file" "$other"; then
        readelf -SW "$file"
        readelf -SW "$other"
        # Translate the first differing byte to a section of the left file.
        python3 - "$file" "$other" <<'PY'
import pathlib, struct, sys
a, b = [pathlib.Path(name).read_bytes() for name in sys.argv[1:]]
pos = next((i for i, (x,y) in enumerate(zip(a,b)) if x != y), min(len(a),len(b)))
off = struct.unpack_from('<Q', a, 40)[0]
width, count, strings = struct.unpack_from('<HHH', a, 58)
sections = [struct.unpack_from('<IIQQQQ', a, off + i*width) for i in range(count)]
names = sections[strings][4] if count else 0
label = 'header or padding'
for name, kind, _, _, start, size in sections:
    if kind != 8 and start <= pos < start+size:
        label = a[names+name:].split(b'\0',1)[0].decode(errors='replace')
        break
print('First mismatch at offset', pos, 'in', label)
PY
        exit 1
    fi
done
sha256sum "$first/tcpp" "$second/tcpp"
for dir in "$first" "$second"; do
    echo "Running suites with $dir/tcpp"
    for suite in smoke abi cpp cxx17 libcxx pp link; do
        TCPP_PLAIN="$PWD/$dir/tcpp" sh "tests/$suite/check.sh"
    done
done
