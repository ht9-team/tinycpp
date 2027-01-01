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
printf '#line 42 "build-policy.schema"\nstatic_assert(__LINE__ == 42);\n' >>"$policy"
cat >>"$pkg/examples/records/CMakeLists.txt" <<'CMAKE'
target_compile_options(records PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/build policy.h")
CMAKE
cd "$tmp"
queue_src="$pkg/examples/queue"
ranking_src="$pkg/examples/ranking"
printf '6 jobs, 42 units\n' >queue-expected
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$pkg/examples/wordcount/main.cpp" \
        "$pkg/examples/wordcount/wordcount.cpp" -o reference
    timeout 5 ./reference <"$pkg/examples/wordcount/input.txt" >actual
    cmp "$pkg/examples/wordcount/expected.txt" actual
    echo "Word count with $compiler and its standard library OK"
    "$compiler" -std=c++17 -pedantic-errors "$queue_src/main.cpp" "$queue_src/jobs.cpp" -o queue-reference
    timeout 5 ./queue-reference >queue-actual
    cmp queue-expected queue-actual
    echo "Job queue with $compiler and its standard library OK"
    "$compiler" -std=c++17 -pedantic-errors "$ranking_src/main.cpp" "$ranking_src/votes.cpp" -o ranking-reference
    timeout 5 ./ranking-reference >ranking-actual
    cmp "$ranking_src/expected.txt" ranking-actual
    echo "Vote ranking with $compiler and its standard library OK"
done
timeout 15 "$pkg/tcpp-standalone" -std=c++17 -I "$pkg/libcxx/include" -I "$pkg/include" \
    "$queue_src/jobs.cpp" -run "$queue_src/main.cpp" >queue-actual
cmp queue-expected queue-actual
echo "Job queue with the relocated standalone compiler and headers OK"
timeout 15 "$pkg/tcpp-standalone" -std=c++17 -I "$pkg/libcxx/include" -I "$pkg/include" \
    "$ranking_src/votes.cpp" -run "$ranking_src/main.cpp" >ranking-actual
cmp "$ranking_src/expected.txt" ranking-actual
echo "Vote ranking with the relocated standalone compiler and headers OK"
for generator in Ninja 'Unix Makefiles'; do
    words="$tmp/words $generator"
    cmake -G "$generator" -S "$pkg/examples/wordcount" -B "$words" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$words"
    test -s "$words/libcounts.a"
    ctest --test-dir "$words" --output-on-failure
    readelf -lWd "$words/wordcount" >headers
    if grep -Eq 'INTERP|NEEDED|RWE' headers; then exit 1; fi
    timeout 5 "$words/wordcount" </dev/null >empty
    test ! -s empty
    printf 'b a b' | timeout 5 "$words/wordcount" >actual
    printf 'a 1\nb 2\n' >expected
    cmp actual expected
    echo "Word count static library and console I/O with $generator OK"
    queue="$tmp/queue $generator"
    cmake -G "$generator" -S "$queue_src" -B "$queue" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    grep -Fq "$pkg/tcpp-standalone" "$queue/compile_commands.json"
    grep -Fq "$pkg/libcxx/include" "$queue/compile_commands.json"
    cmake --build "$queue"
    test -s "$queue/libjobs.a"
    nm -g --defined-only "$queue/libjobs.a" | grep -E ' T _ZN8JobQueue4takeEv$'
    nm -u "$queue/CMakeFiles/queue-demo.dir/main.cpp.o" | grep -E ' U _ZN8JobQueue4takeEv$'
    ctest --test-dir "$queue" --output-on-failure --no-tests=error
    readelf -lWd "$queue/queue-demo" >headers
    if grep -Eq 'INTERP|NEEDED|RWE' headers; then exit 1; fi
    timeout 5 "$queue/queue-demo" >queue-actual
    cmp queue-expected queue-actual
    echo "Move-only jobs across the static library and client with $generator OK"
    ranking="$tmp/ranking $generator"
    cmake -G "$generator" -S "$ranking_src" -B "$ranking" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    grep -Fq "$pkg/tcpp-standalone" "$ranking/compile_commands.json"
    grep -Fq "$pkg/libcxx/include" "$ranking/compile_commands.json"
    cmake --build "$ranking"
    test -s "$ranking/libvotes.a"
    nm -g --defined-only "$ranking/libvotes.a" | awk '$2=="T" && $3 ~ /^_Z10rank_votes/ {print $3}' >ranking-exports
    nm -u "$ranking/CMakeFiles/ranking.dir/main.cpp.o" | awk '$1=="U" && $2 ~ /^_Z10rank_votes/ {print $2}' >ranking-imports
    test "$(wc -l <ranking-exports)" -eq 1
    cmp ranking-exports ranking-imports
    ctest --test-dir "$ranking" --output-on-failure --no-tests=error
    readelf -lWd "$ranking/ranking" >headers
    if grep -Eq 'INTERP|NEEDED|RWE' headers; then exit 1; fi
    timeout 5 "$ranking/ranking" >ranking-actual
    cmp "$ranking_src/expected.txt" ranking-actual
    echo "Vote ranking across the static library and client with $generator OK"
    hooks="$tmp/hooks $generator"
    cmake -G "$generator" -S "$pkg/examples/hooks" -B "$hooks" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$hooks"
    ctest --test-dir "$hooks" --output-on-failure
    test -s "$hooks/libdefaults.a"
    for app in basic custom; do
        readelf -lWd "$hooks/$app" >headers
        if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    done
    echo "Weak hooks static library with $generator OK"
    adapters="$tmp/adapters $generator"
    cmake -G "$generator" -S "$pkg/examples/adapters" -B "$adapters" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$adapters"
    test -s "$adapters/libadapter.a"
    nm -g --defined-only "$adapters/libadapter.a" | grep -F on_channel
    nm -u "$adapters/CMakeFiles/counter.dir/main.cpp.o" | grep -F on_channel
    ctest --test-dir "$adapters" --output-on-failure
    readelf -lWd "$adapters/counter" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    echo "Dependent parameter static library with $generator OK"
    weights="$tmp/weights $generator"
    cmake -G "$generator" -S "$pkg/examples/weights" -B "$weights" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$weights"
    test -s "$weights/libweights.a"
    ctest --test-dir "$weights" --output-on-failure
    readelf -lWd "$weights/samples" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    echo "Indexed template static library with $generator OK"
    forward="$tmp/forward $generator"
    cmake -G "$generator" -S "$pkg/examples/forward" -B "$forward" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$forward"
    test -s "$forward/libpricing.a"
    ctest --test-dir "$forward" --output-on-failure
    readelf -lWd "$forward/invoice" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    echo "Forward ABI static library with $generator OK"
    dispatch="$tmp/dispatch $generator"
    cmake -G "$generator" -S "$pkg/examples/dispatch" -B "$dispatch" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$dispatch"
    test -s "$dispatch/libsensors.a"
    nm -g --defined-only "$dispatch/libsensors.a" | grep -E ' W _ZnwmSt11align_val_t$'
    nm -g --defined-only "$dispatch/CMakeFiles/monitor.dir/main.cpp.o" | grep -E ' W _ZdlPvmSt11align_val_t$'
    nm -g --defined-only "$dispatch/libsensors.a" | grep -E ' T _ZN16CalibrationCheckD1Ev$'
    nm -u "$dispatch/CMakeFiles/monitor.dir/main.cpp.o" | grep -E ' U _ZN16CalibrationCheckD1Ev$'
    nm -g --defined-only "$dispatch/libsensors.a" | grep -E ' T _ZN7SettingC1ERK(7Setting|S_)$'
    nm -u "$dispatch/CMakeFiles/monitor.dir/main.cpp.o" | grep -E ' U _ZN7SettingC1ERK(7Setting|S_)$'
    nm -g --defined-only "$dispatch/libsensors.a" | grep -E ' T _ZN17CalibrationReportD1Ev$'
    nm -u "$dispatch/CMakeFiles/monitor.dir/main.cpp.o" | grep -E ' U _ZN17CalibrationReportD1Ev$'
    ctest --test-dir "$dispatch" --output-on-failure
    printf 'calibrated to 42\n' >expected-report
    "$dispatch/monitor" >actual-report
    diff -u expected-report actual-report
    readelf -lWd "$dispatch/monitor" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    echo "Cross-archive dynamic_cast, covariant return and sized aligned delete with $generator OK"
    echo "Out-of-line calibration destructor exception with $generator OK"
    echo "Defaulted configuration construction and failed copy with $generator OK"
    echo "Shared calibration report finalized once with $generator OK"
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
    # Install an archive, relocate its prefix and consume only the exported
    # target. The client must not need the source tree or a manual -I flag.
    src="$tmp/library $generator"
    lib="$tmp/archive $generator"
    prefix="$tmp/relocated $generator"
    client="$tmp/client $generator"
    cp -R "$pkg/examples/measure" "$src"
    cmake -G "$generator" -S "$src" -B "$lib" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake"
    cmake --build "$lib"
    cmake --install "$lib" --prefix "$tmp/install"
    mv "$tmp/install" "$prefix"
    mv "$src/client" "$tmp/reader $generator"
    mv "$src" "$tmp/hidden"
    cmake -G "$generator" -S "$tmp/reader $generator" -B "$client" \
        -DCMAKE_TOOLCHAIN_FILE="$pkg/cmake/TinyCPP.cmake" \
        -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    grep -Fq "$prefix/include" "$client/compile_commands.json"
    cmake --build "$client"
    ctest --test-dir "$client" --output-on-failure
    # Both int overloads must be pulled from the installed archive even
    # though their object contains no strong, non-template definitions.
    provider="$lib/CMakeFiles/measure.dir/threshold.cpp.o"
    consumer="$client/CMakeFiles/reader.dir/reader.cpp.o"
    readelf -sW "$lib/CMakeFiles/measure.dir/measure.cpp.o" |
        awk '$5=="GLOBAL" && $7!="UND" && $3>0 && /OriginC2E(ii|l)$/ {print $8}' | sort -u >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /OriginC2E(ii|l)$/ {print $8}' | sort -u >imports
    if test "$(wc -l <imports)" -ne 2 || ! cmp imports exports; then
        cat imports exports >&2
        exit 1
    fi
    echo "Installed direct and shared virtual base constructors with $generator OK"
    readelf -sW "$lib/CMakeFiles/measure.dir/measure.cpp.o" >measure.symbols
    readelf -sW "$consumer" >reader.symbols
    readelf -rW "$lib/CMakeFiles/measure.dir/measure.cpp.o" "$consumer" >relocations
    if grep 'sample_origin' relocations; then exit 1; fi
    awk '$5=="GLOBAL" && $7!="UND" && $3>0 && /Measured4readEv$/ {print $8}' measure.symbols >exports
    awk '$7=="UND" && /Measured4readEv$/ {print $8}' reader.symbols >imports
    if test "$(wc -l <imports)" -ne 1 || ! cmp imports exports; then
        cat imports exports >&2
        exit 1
    fi
    echo "Installed decltype member pointer and unevaluated base with $generator OK"
    readelf -sW "$provider" >provider.symbols
    awk '$5=="WEAK" && $7!="UND" && /reading_value[$]/ {print $8}' provider.symbols >exports
    awk '$7=="UND" && /reading_value[$]/ {print $8}' reader.symbols >imports
    if test "$(wc -l <imports)" -ne 1 || ! cmp imports exports; then
        cat imports exports >&2
        exit 1
    fi
    echo "Installed trailing result template with $generator OK"
    if grep -Eq 'GLOBAL +DEFAULT +[0-9]+' provider.symbols; then exit 1; fi
    awk '$5=="WEAK" && $7!="UND" && /above[$]KM[$]/ {print $8}' provider.symbols | sort >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /above[$]KM[$]/ {print $8}' | sort >imports
    if test "$(wc -l <imports)" -ne 2; then cat imports exports >&2; exit 1; fi
    cmp imports exports
    awk '$5=="WEAK" && $7!="UND" && /allows[$]KM[$]/ {print $8}' provider.symbols >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /allows[$]KM[$]/ {print $8}' >imports
    if test "$(wc -l <imports)" -ne 1; then cat imports exports >&2; exit 1; fi
    cmp imports exports
    echo "Installed class template member instance with $generator OK"
    awk '$5=="WEAK" && $7!="UND" && /adjusted/ {print $8}' provider.symbols | sort -u >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /adjusted/ {print $8}' | sort -u >imports
    if test "$(wc -l <imports)" -ne 2; then cat imports exports provider.symbols >&2; exit 1; fi
    cmp imports exports
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /RunningSum/ {print $8}' provider.symbols | sort >exports
    readelf -sW "$consumer" | awk '$7=="UND" && $3==0 && /RunningSum/ {print $8}' | sort >imports
    if test "$(wc -l <imports)" -ne 2 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        readelf -sW "$consumer" >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /Interval.*(C1|D1|cl)E/ {print $8}' provider.symbols | sort >exports
    readelf -sW "$consumer" | awk '$7=="UND" && $3==0 && /Interval.*(C1|D1|cl)E/ {print $8}' | sort >imports
    if test "$(wc -l <imports)" -ne 3 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        readelf -sW "$consumer" >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /Calibration.*C1E/ {print $8}' provider.symbols >exports
    readelf -sW "$consumer" | awk '$7=="UND" && $3==0 && /Calibration.*C1E/ {print $8}' >imports
    if test "$(wc -l <imports)" -ne 1 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /weighted/ {print $8}' provider.symbols | sort -u >exports
    readelf -sW "$consumer" | awk '$7=="UND" && $3==0 && /weighted/ {print $8}' | sort -u >imports
    if test "$(wc -l <imports)" -ne 2 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /Adjustment.*convert/ {print $8}' provider.symbols | sort -u >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /Adjustment.*convert/ {print $8}' | sort -u >imports
    if test "$(wc -l <imports)" -ne 2 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /visit_sample/ {print $8}' provider.symbols >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /visit_sample/ {print $8}' >imports
    if test "$(wc -l <imports)" -ne 1 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        exit 1
    fi
    awk '$5=="WEAK" && $7!="UND" && $3>0 && /Threshold.*normalize/ {print $8}' provider.symbols | sort >exports
    readelf -sW "$consumer" | awk '$7=="UND" && /Threshold.*normalize/ {print $8}' | sort >imports
    if test "$(wc -l <imports)" -ne 2 || ! cmp imports exports; then
        cat imports exports provider.symbols >&2
        exit 1
    fi
    echo "Installed mixed template imports with $generator OK"
    echo "Installed generic visitor specialization with $generator OK"
    echo "Installed imported static and instance overloads with $generator OK"
    echo "Installed typed non-type parameter prefixes with $generator OK"
    echo "Installed constructor with a lambda callback field with $generator OK"
    echo "Installed out-of-class constructor, destructor and operator with $generator OK"
    echo "Installed extern class and shared static storage with $generator OK"
    echo "Installed template template arguments with $generator OK"
    echo "Installed member template overloads with $generator OK"
    readelf -lWd "$client/reader" >headers
    if grep -Eq 'INTERP|NEEDED' headers; then exit 1; fi
    test "$("$client/reader")" = "calibrated"
    mv "$tmp/hidden" "$src"
    # CMake install may compare mtimes at whole-second resolution.
    sleep 1
    # A private header changes only the archive and the link result.
    printf '#pragma once\nconstexpr int scale = 5;\n' >"$src/calibration.h"
    cmake --build "$lib" --verbose >library.log
    grep -F 'measure.cpp' library.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    if grep -F 'threshold.cpp' library.log | grep -F 'tcpp-standalone' | grep -F ' -c '; then exit 1; fi
    cmake --install "$lib" --prefix "$prefix"
    cmake --build "$client" --verbose >client.log
    if grep -F 'tcpp-standalone' client.log | grep -F ' -c '; then exit 1; fi
    test "$("$client/reader")" = "out of range"
    # Changing the public enum requires a matching rebuild on both sides.
    sleep 1
    sed -i 's/primary = 251/primary = 250/' "$src/include/measure.h"
    cmake --build "$lib" --verbose >library.log
    grep -F 'measure.cpp' library.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    grep -F 'threshold.cpp' library.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    cmake --install "$lib" --prefix "$prefix"
    cmake --build "$client" --verbose >client.log
    grep -F 'reader.cpp' client.log | grep -F 'tcpp-standalone' | grep -F ' -c '
    test "$("$client/reader")" = "out of range"
    ctest --test-dir "$client" --output-on-failure
    cmake --build "$lib" --verbose >unchanged.log
    cmake --build "$client" --verbose >>unchanged.log
    if grep -F 'tcpp-standalone' unchanged.log; then exit 1; fi
    echo "Relocated CMake static package and incremental client with $generator OK"
    echo "Packaged CMake toolchain with $generator OK"
done
