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
    cmake -G "$generator" -S "$pkg/examples/records" -B "$build" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    grep -Fq "$pkg/tcpp-standalone" "$build/compile_commands.json"
    grep -Fq "$pkg/libcxx/include" "$build/compile_commands.json"
    grep -Fq 'set(CMAKE_CXX_SIZEOF_DATA_PTR "8")' "$build"/CMakeFiles/*/CMakeCXXCompiler.cmake
    cmake --build "$build" --verbose
    ctest --test-dir "$build" --output-on-failure
    test -s "$build/librecords.a"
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
    echo "Packaged CMake toolchain with $generator OK"
done
