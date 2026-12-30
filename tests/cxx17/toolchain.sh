#!/bin/sh
# Run with the packaged compiler and headers, outside the source tree.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
pkg="$tmp/tinycpp sdk"
mkdir "$pkg"
cp "${1:-tcpp-standalone}" "$pkg/tcpp-standalone"
cp -R cmake include libcxx examples "$pkg/"
# Inject a project policy only into the library. Its absolute path contains
# spaces and it is never mentioned by a source-level include directive.
policy="$pkg/examples/records/build policy.h"
printf 'static_assert(__cplusplus == 201703L);\n' >"$policy"
cat >>"$pkg/examples/records/CMakeLists.txt" <<'CMAKE'
target_compile_options(records PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/build policy.h")
CMAKE
cd "$tmp"
for generator in Ninja 'Unix Makefiles'; do
    build="$tmp/build $generator"
    cp "$pkg/examples/records/defaults.h" "$tmp/defaults.h"
    cmake -G "$generator" -S "$pkg/examples/records" -B "$build" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    grep -Fq "$pkg/tcpp-standalone" "$build/compile_commands.json"
    grep -Fq "$pkg/libcxx/include" "$build/compile_commands.json"
    grep -Fq 'set(CMAKE_CXX_SIZEOF_DATA_PTR "8")' "$build"/CMakeFiles/*/CMakeCXXCompiler.cmake
    cmake --build "$build" --verbose
    ctest --test-dir "$build" --output-on-failure
    test -s "$build/librecords.a"
    nm -g --defined-only "$build/CMakeFiles/records.dir/limits.cpp.o" >symbols
    grep -Eq ' D _ZN6Policy5limitE$' symbols
    if grep -Eq ' [TW] ' symbols; then exit 1; fi
    test "$("$build/report")" = "within limit"
    readelf -lWd "$build/report" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    # Changing a transitive library header must invalidate the client.
    touch "$pkg/libcxx/include/utility"
    cmake --build "$build" --verbose >rebuild.log
    grep -F 'main.cpp' rebuild.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    if grep -F 'sum.cpp' rebuild.log | grep -F 'tcpp-standalone' | grep -F ' -c '; then exit 1; fi
    ctest --test-dir "$build" --output-on-failure
    printf 'static_assert(sizeof(long) == 8);\n' >>"$policy"
    cmake --build "$build" --verbose >policy.log
    grep -F 'sum.cpp' policy.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    if grep -F 'main.cpp' policy.log | grep -F 'tcpp-standalone' | grep -F ' -c '; then exit 1; fi
    ctest --test-dir "$build" --output-on-failure
    # Only the archive data member depends on this header. Relinking
    # must resolve its changed data without recompiling either client.
    printf '#pragma once\nconstexpr int default_limit = 40;\n' >"$pkg/examples/records/defaults.h"
    cmake --build "$build" --verbose >limits.log
    grep -F 'limits.cpp' limits.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    if grep -E '(main|sum)\.cpp' limits.log | grep -F 'tcpp-standalone' | grep -F ' -c '; then exit 1; fi
    test "$("$build/report")" = "over limit"
    ctest --test-dir "$build" --output-on-failure
    cp "$tmp/defaults.h" "$pkg/examples/records/defaults.h"
    echo "Archive reference relink with $generator OK"
    echo "Packaged CMake toolchain with $generator OK"
done
