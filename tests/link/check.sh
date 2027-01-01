#!/bin/sh
set -eu
export LC_ALL=C
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
reject() {
    if "$tcpp" "$@" >out 2>err; then
        echo "unexpected success: $*" >&2
        exit 1
    fi
    grep -F '[ERROR]' err
}
sh "$root/tests/link/weak.sh" "$root" "$tcpp"
sh "$root/tests/link/stream-runtime.sh" "$root" "$tcpp"
for directive in '#pragma weak' '#pragma weak a = b' '#pragma weak 17'; do
    echo "$directive" >bad-weak.cpp
    reject -c bad-weak.cpp -o bad-weak.o
    grep -F 'expected one assembler name' err
done
check_image() {
    readelf -h "$1" | grep -qE 'Type: +EXEC'
    readelf -lW "$1" >phdr
    readelf -dW "$1" >>phdr
    grep -q 'GNU_STACK.*RW ' phdr
    if grep -Eq 'INTERP|NEEDED|RWE' phdr; then exit 1; fi
}
PATH=/nonexistent "$tcpp" "$root/tests/smoke/main.cpp"
check_image a.out
result=0
./a.out || result=$?
test "$result" -eq 42
src=$root/examples/totals
PATH=/nonexistent "$tcpp" -static "$src/main.cpp" "$src/totals.cpp" -o totals
check_image totals
printf 'Total: 42\nDone\n' >expected
timeout 5 ./totals >actual
cmp expected actual
"$tcpp" -c "$src/main.cpp" -o main.o
"$tcpp" -c "$src/totals.cpp" -o totals.o
"$tcpp" main.o totals.o -o objects
cmp totals objects
"$tcpp" main.o "$src/totals.cpp" -o mixed
cmp totals mixed
"$tcpp" "$root/tests/abi/record.cpp" "$root/tests/abi/record-main.cpp" -o records
timeout 5 ./records
"$tcpp" "$root/tests/abi/caller.cpp" "$root/tests/abi/library.cpp" -o calls
timeout 5 ./calls

cat >args.c <<'EOF_C'
int zero[16];
int main(int argc, char **argv) {
    if (zero[7] || argc != 3 || argv[1][0] != 'Z' || argv[2][0] != 'X') return 3;
    zero[7] = 9;
    return zero[7] != 9;
}
EOF_C
cc -fno-stack-protector -fno-asynchronous-unwind-tables -c args.c -o args.o
readelf -SWsr args.o
"$tcpp" args.o -o args
./args Zebra X
cat >start.S <<'EOF_S'
.globl _start
_start:
    mov $60,%eax
    xor %edi,%edi
    syscall
EOF_S
cc -c start.S -o start.o
"$tcpp" -nostdlib start.o -o bare
check_image bare
./bare
reject -nostdlib main.o totals.o -o bare
./bare
reject main.o -o totals
grep -qF 'undefined symbol' err
cmp totals objects
reject main.o main.o -o totals
grep -qF 'duplicate global' err
reject totals.o -o totals
grep -qF 'entry point' err
reject main.o totals.o -o totals.o
"$tcpp" main.o totals.o -o once-more
cmp totals once-more
printf 'invalid' >bad.o
reject bad.o
head -c 128 main.o >truncated.o
reject truncated.o
reject -c main.o totals.o
reject -static -E "$src/main.cpp"
echo 'Standalone static ELF, argv, BSS, runtime, linkage errors and output preservation OK'

# Both object writers and both linkers must agree on section order. Keep
# the library first for a deterministic link-order regression.
for srcfile in init-lib init-main; do
    "$tcpp" -std=c++17 -c "$root/tests/link/$srcfile.cpp" -o "$srcfile.o"
    g++ -std=c++17 -pedantic-errors -O0 -fno-pie -fno-stack-protector -c "$root/tests/link/$srcfile.cpp" -o "host-$srcfile.o"
    readelf -SW "$srcfile.o" | grep -E '\.init_array +INIT_ARRAY'
    readelf -rW "$srcfile.o" | grep -F '.rela.init_array'
done
for lib in init-lib.o host-init-lib.o; do
    for app in init-main.o host-init-main.o; do
        echo "Global startup order with $lib $app"
        "$tcpp" "$lib" "$app" -o startup
        check_image startup
        timeout 5 ./startup Alpha Beta
        g++ -no-pie "$lib" "$app" -o startup-host
        timeout 5 ./startup-host Alpha Beta
    done
done
"$tcpp" "$root/tests/link/init-lib.cpp" -run "$root/tests/link/init-main.cpp" Alpha Beta
reject -nostdlib start.o init-lib.o init-main.o -o bare
grep -Fq 'initializers require' err
timeout 5 ./bare
for code in 'int f(); constexpr int n=f();' 'int f(); constexpr auto n=f();' \
    'int x = [=]{return 3;}();' 'int x = [&]{return 3;}();' \
    'int x = [this]{return 3;}();' 'int x; auto y=[&n=x+2]{return n;};'
do
    echo "$code" >invalid-init.cpp
    for compiler in "$tcpp" g++ clang++; do
        status=0
        timeout 10 "$compiler" -std=c++17 -fsyntax-only invalid-init.cpp >out 2>err || status=$?
        if test "$status" -ne 1; then echo "unexpected $compiler result $status for $code"; exit 1; fi
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'ELF init arrays, dynamic globals, nonlocal lambdas and mixed startup order OK'

# Use the array-based termination ABI with both compilers. The default
# hosted G++ ABI uses __cxa_atexit, which requires a separate runtime.
printf 'start1\nstart2\nstart3\nstart4\nstart3\nopen\nmain\nclose\nstop3\nstop4\nstop3\nstop2\nstop1\nlast\n' >lifetime-expected
for srcfile in lifetime-lib lifetime-main; do
    "$tcpp" -std=c++17 -c "$root/tests/link/$srcfile.cpp" -o "$srcfile.o"
    g++ -std=c++17 -pedantic-errors -O0 -fno-pie -fno-stack-protector -fno-exceptions -fno-use-cxa-atexit \
        -c "$root/tests/link/$srcfile.cpp" -o "host-$srcfile.o"
    readelf -SW "$srcfile.o" | grep -E '\.fini_array +FINI_ARRAY'
    readelf -rW "$srcfile.o" | grep -F '.rela.fini_array'
done
for lib in lifetime-lib.o host-lifetime-lib.o; do
    for app in lifetime-main.o host-lifetime-main.o; do
        echo "Global object lifetime with $lib $app"
        "$tcpp" "$lib" "$app" -o lifetime
        check_image lifetime
        g++ -no-pie "$lib" "$app" -o lifetime-host
        for exe in lifetime lifetime-host; do
            status=0
            timeout 5 "./$exe" X >lifetime-actual || status=$?
            if test "$status" -ne 37; then cat lifetime-actual; echo "$exe exit $status" >&2; exit 1; fi
            diff -u lifetime-expected lifetime-actual
        done
    done
done
# A destructor alone also requires exit handling even without a constructor.
cat >final-only.cpp <<'EOF_CPP'
extern "C" int puts(const char *);
struct Final { ~Final() { puts("done"); } };
Final x;
int main() { return 0; }
EOF_CPP
"$tcpp" -c final-only.cpp -o final-only.o
"$tcpp" final-only.o -o final-only
timeout 5 ./final-only >final-output
grep -Fx done final-output
reject -nostdlib start.o final-only.o -o bare
grep -Fq 'initializers require' err
echo 'Global constructors, reverse finalization and preserved main status OK'

# Both translation units include the same definitions. Compare function
# pointers as well as state, then verify the ELF binding before linking.
check_static_template() {
    status=0
    timeout 5 "./$1" >static-template-output || status=$?
    if test "$status" -ne 42 || test -s static-template-output; then
        cat static-template-output >&2
        echo "$1 static template status $status" >&2
        exit 1
    fi
}
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$root/tests/link/static-template-lib.cpp" \
        "$root/tests/link/static-template-main.cpp" -o "static-template-$compiler"
    check_static_template "static-template-$compiler"
done
for unit in static-template-lib static-template-main; do
    "$tcpp" -std=c++17 -c "$root/tests/link/$unit.cpp" -o "$unit.o"
    readelf -sW "$unit.o" >"$unit.symbols"
    if ! awk '
        $4=="FUNC" && /seeded[$]fn[$]/ && $5=="LOCAL" {body=1}
        $4=="OBJECT" && /[$]local.*seeded[$]fn[$]/ && $5=="LOCAL" {value=1}
        $4=="OBJECT" && /[$]guard.*seeded[$]fn[$]/ && $5=="LOCAL" {guard=1}
        $4=="FUNC" && /shared[$]fn[$]/ && $5=="WEAK" {shared=1}
        $4=="OBJECT" && /[$]local.*shared[$]fn[$]/ && $5=="WEAK" {common=1}
        END {exit !(body && value && guard && shared && common)}
    ' "$unit.symbols"; then cat "$unit.symbols" >&2; exit 1; fi
done
PATH=/nonexistent "$tcpp" static-template-lib.o static-template-main.o -o static-template
check_image static-template
check_static_template static-template
g++ -no-pie static-template-main.o static-template-lib.o -o static-template-host
check_static_template static-template-host
for code in 'template<class T> static int f(T); int g(){return f(1);}' \
            'template<class T> static int f(T); int (*p)(int)=&f<int>;'; do
    echo "$code" >missing-static.cpp
    reject -std=c++17 -c missing-static.cpp -o missing-static.o
    grep -Fq 'missing internal function definition' err
done
echo 'template<class T> static int f(T); using R=decltype(f(1)); R n;' >unused-static.cpp
"$tcpp" -std=c++17 -c unused-static.cpp -o unused-static.o
readelf -sW unused-static.o >unused-symbols
if grep -Fq 'f$fn$' unused-symbols; then cat unused-symbols >&2; exit 1; fi
echo 'Internal template functions, guards, specializations and shared external addresses OK'

# Record the whole process. Startup completes after early, and a failed
# attempt does not discard the nested static it successfully initialized.
check_static_exit() {
    echo "Checking static destruction with $1"
    status=0
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 "./$1" X >static-exit-actual || status=$?
    if test "$status" -ne 42; then
        cat static-exit-actual >&2
        echo "$1 exit $status" >&2
        exit 1
    fi
    diff -u "$root/tests/link/static-exit.expected" static-exit-actual
}
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$root/tests/link/static-exit-lib.cpp" \
        "$root/tests/link/static-exit-main.cpp" -o "static-exit-$compiler"
    check_static_exit "static-exit-$compiler"
done
for unit in static-exit-lib static-exit-main; do
    "$tcpp" -std=c++17 -c "$root/tests/link/$unit.cpp" -o "$unit.o"
    nm -g --defined-only "$unit.o" | grep -E ' V __tinycpp_exit_top_v1$'
    if nm -u "$unit.o" | grep -E '(__cxa_atexit|__cxa_guard_|__dso_handle)'; then exit 1; fi
done
if nm main.o | grep -F __tinycpp_exit_top_v1; then exit 1; fi
PATH=/nonexistent "$tcpp" static-exit-lib.o static-exit-main.o -o static-exit
check_image static-exit
check_static_exit static-exit
g++ -no-pie static-exit-lib.o static-exit-main.o -o static-exit-host
check_static_exit static-exit-host
# Extract the library after the client. Both sides of exception propagation
# use TinyCPP objects, including when the host supplies ASan and allocation.
ar rcs libstatic-exit.a static-exit-lib.o
PATH=/nonexistent "$tcpp" static-exit-main.o libstatic-exit.a -o static-exit-archive
check_image static-exit-archive
check_static_exit static-exit-archive
g++ -no-pie -fsanitize=address static-exit-main.o libstatic-exit.a -o static-exit-asan
check_static_exit static-exit-asan
echo 'Global and local static completion order, nested initialization and retry OK'

for side in left right; do
    "$tcpp" -std=c++17 "-DSTATIC_EXIT_ENTRY=exit_$side" -c "$root/tests/link/static-exit-thread.cpp" \
        -o "static-exit-$side.o"
done
g++ -std=c++17 -pthread -no-pie "$root/tests/link/static-exit-thread.cpp" \
    static-exit-left.o static-exit-right.o -o static-exit-thread
printf 'joined\neight lanes released\nthread exit\n' >thread-expected
timeout 15 ./static-exit-thread >thread-actual
diff -u thread-expected thread-actual
echo 'Shared inline guards and eight concurrent static registrations across two objects and 16 threads OK'

# An early hosted exit can reach a fini slot before the corresponding
# constructor has run. Do not destroy its object or wait for a missing mark.
cat >early.cpp <<'EOF_CPP'
extern "C" void exit(int);
extern "C" int puts(const char *);
struct Global {
    int value;
    Global(int n) : value(n) { if (n == 2) exit(27); }
    ~Global() { puts(value == 1 ? "first" : "unexpected"); }
};
Global one(1);
Global two(2);
Global three(3);
int main() { return 1; }
EOF_CPP
"$tcpp" -std=c++17 -c early.cpp -o early.o
g++ -no-pie early.o -o early
status=0
timeout 5 ./early >early-output || status=$?
test "$status" -eq 27
printf 'first\n' >early-expected
diff -u early-expected early-output

# A large static aggregate should not reserve its size in the caller's frame.
cat >large-static.cpp <<'EOF_CPP'
struct Page { char data[131072]; ~Page() { if (data[7] != 42) __builtin_abort(); } };
Page *pages() { static Page buffers[2] = {}; return buffers; }
int main() {
    Page *p = pages();
    if (p[0].data[7] || p[1].data[7]) return 1;
    p[0].data[7] = p[1].data[7] = 42;
    return p != pages();
}
EOF_CPP
"$tcpp" -std=c++17 large-static.cpp -o large-static
(ulimit -s 128; timeout 5 ./large-static)
echo 'Hosted early exit and 256 KiB static array on a 128 KiB stack OK'

cat >argv.cpp <<'EOF_CPP'
extern "C" int puts(const char *);
int main(int argc, char *argv[]) {
    if (argc != 4 || argv[argc] != nullptr) return 1;
    puts(argv[0]);
    puts(argv[1]);
    puts(argv[2]);
    puts(argv[3]);
    return 27;
}
EOF_CPP
mkdir run
cd run
printf '../argv.cpp\nhello world\n-d\n--version\n' >expected
result=0
PATH=/nonexistent "$tcpp" -run ../argv.cpp 'hello world' -d --version >actual || result=$?
test "$result" -eq 27
cmp expected actual
test ! -e a.out
"$tcpp" "$src/totals.cpp" -run "$src/main.cpp" >actual
cmp ../expected actual
reject -o bad -run ../argv.cpp
reject -run
reject -E -run ../argv.cpp
printf 'int main(int x){return x;}\n' >invalid.cpp
reject -run invalid.cpp
echo 'Trusted child execution, argument forwarding and exit status OK'

cd ..
mkdir libs
cat > app.cpp <<'CPP'
int ignored();
int twice();
int unique_name() { return 4; }
int main() { return twice() != 42; }
CPP
echo 'int base() { return 21; }' >base.cpp
echo 'int base(); int twice() { return 2 * base(); }' >twice.cpp
echo 'int ignored() { return 0; } int unique_name() { return 0; }' >ignored.cpp
for mod in app twice ignored; do
    "$tcpp" -c "$mod.cpp" -o "$mod.o"
done
g++ -std=c++17 -fno-asynchronous-unwind-tables -c base.cpp -o very_long_member_name.o
ar rcs libs/libmath.a very_long_member_name.o ignored.o twice.o
PATH=/nonexistent "$tcpp" app.o -Llibs -lmath -o linked
check_image linked
./linked
"$tcpp" app.cpp -l math -L missing -L libs -o searched
cmp linked searched
"$tcpp" app.o libs/libmath.a -o direct
cmp linked direct
reject libs/libmath.a app.o -o linked
grep -qF 'undefined symbol' err
"$tcpp" libs/libmath.a app.o libs/libmath.a -o repeated
cmp linked repeated
ar rcs start.a start.o
"$tcpp" -nostdlib start.a -o bare
./bare
ar rcs source.a app.o
"$tcpp" source.a libs/libmath.a -o from_archive
./from_archive
reject app.o -lmath
reject app.o -Llibs -lmath -o libs/libmath.a
reject -c app.cpp -Llibs -lmath
reject app.o -Llibs -l
head -c 65 libs/libmath.a > truncated.a
reject app.o truncated.a -o linked
grep -qF 'archive' err
head -c -1 libs/libmath.a > truncated.a
reject app.o truncated.a -o linked
ar rcsT thin.a twice.o
reject app.o thin.a -o linked
cmp linked direct
echo 'Static archive extraction, order, entry points, lookup and error handling OK'

# A strong definition supersedes weak definitions regardless of order.
echo 'extern "C" int answer() {return 42;}' >strong.cpp
echo 'extern "C" int answer(); int main(){return answer()!=42;}' >use.cpp
echo '__attribute__((weak)) int answer(void){return 7;}' >weak.c
cc -fno-asynchronous-unwind-tables -c weak.c -o weak.o
"$tcpp" use.cpp weak.o strong.cpp -o resolved
./resolved
"$tcpp" use.cpp strong.cpp weak.o -o resolved
./resolved
ar rcs libweak.a weak.o
echo 'extern "C" int answer(); int main(){return answer()!=7;}' >use.cpp
"$tcpp" use.cpp libweak.a -o weak_archive
./weak_archive
echo 'Weak archive members and strong definition precedence OK'

ulimit -c 0
printf '#include <stdlib.h>\nint main(){abort();}\n' >abort.cpp
echo 'int main(){__builtin_abort();}' >builtin.cpp
cat >assert.cpp <<'EOF_ASSERT'
#define NDEBUG
#include <cassert>
int disabled() {
    int calls = 0;
    assert(++calls == 1);
    return calls;
}
#undef NDEBUG
#include <cassert>
int main() {
    if (disabled()) return 1;
    int calls = 0;
    assert(++calls == 1);
    if (calls != 1) return 2;
#ifdef TRIGGER_ASSERT
    assert(false);
    return 3;
#else
    return 0;
#endif
}
EOF_ASSERT
"$tcpp" -I "$root/libcxx/include" -run assert.cpp
for file in abort.cpp builtin.cpp assert.cpp; do
    "$tcpp" -DTRIGGER_ASSERT -I "$root/include" -I "$root/libcxx/include" "$file" -o abort-test
    python3 - <<'PY'
import signal, subprocess
status = subprocess.run(["./abort-test"], timeout=3).returncode
if status != -signal.SIGABRT:
    raise SystemExit(f"expected SIGABRT, got {status}")
PY
done
echo 'Built-in abort raises SIGABRT in the child OK'
