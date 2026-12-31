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
# A destructor alone also requires exit handling, even with no init entries.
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
