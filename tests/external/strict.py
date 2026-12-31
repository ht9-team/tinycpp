"""Keep extension diagnostics and portable controls separate from the survey."""
import json
import os
from pathlib import Path
import re
import subprocess

root = Path.cwd()
out = root / "build/comparison"
sources = root / "build/gcc-cases"
survey = json.loads((out / "gcc-summary.json").read_text())
compilers = {"g++": "g++", "clang++": "clang++",
             "plain": root / "build/plain/tcpp", "standalone": root / "build/standalone/tcpp2"}

# The historical syntax survey passes -w. Some versions of GCC and Clang
# suppress extension diagnostics even in conjunction with -pedantic-errors.
strict = {}
for name, status in survey["files"].items():
    if status != "unsupported":
        continue
    row = strict[name] = {}
    for label in ("g++", "clang++"):
        p = subprocess.run([label, "-std=c++17", "-pedantic-errors", "-fsyntax-only", sources / name],
                           timeout=10, text=True, capture_output=True)
        if p.returncode not in (0, 1):
            raise SystemExit(f"{label} failed on {name}: {p.stderr}")
        row[label] = dict(exit=p.returncode, diagnostic=p.stderr[:600])
    print("Strict GCC source", name, [x["exit"] for x in row.values()], flush=True)


def replace_once(source, before, after):
    if source.count(before) != 1:
        raise ValueError(f"expected one occurrence of {before!r}")
    return source.replace(before, after)


def controls():
    # f1 is the only function in this source using standard alignof(type).
    path = "cpp0x/alignof7.C"
    lines = (sources / path).read_text().splitlines()
    parts = [line for line in lines if line.startswith(("#include", "template <class T> void f1(",
                                                        "template void f1<int>("))]
    if len(parts) != 3:
        raise ValueError("missing alignof7 function or explicit instantiation")
    yield path, "f1 only", "\n".join(parts) + "\nint main(){f1<int>(alignof(int)); return 0;}\n"

    path = "cpp1z/init-statement2.C"
    source = replace_once((sources / path).read_text(), "({ int a; 1;})", "1")
    yield path, "replace GNU statement expression with its value", source + """
int g = 5, sum, locks, calls;
int foo() { ++calls; return 12; }
void bar(int n) { sum += n; }
void lock() { ++locks; }
int main() {
    f(); f2(12); f3(2); f4();
    return g != 7 || sum != 37 || calls != 3 || locks != 1;
}
"""
    path = "cpp1z/noexcept-type14.C"
    source = replace_once((sources / path).read_text(), 'asm volatile ("" : : : "memory")', '(void)0')
    yield path, "omit extended assembly", source + """
int calls;
void f3(decltype(foo) *p) { p(); ++calls; }
void f4(decltype(foo) *p) { p(); ++calls; }
int main() { bar(); return calls != 2; }
"""
    path = "cpp0x/nullptr22.C"
    source, count = re.subn(r" __attribute__\(\([^\n;]+\)\)(?=;)", "", (sources / path).read_text())
    if count != 3:
        raise ValueError("unexpected nullptr22 attributes")
    source = replace_once(source, "__null", "nullptr")
    yield path, "remove warning attributes and use nullptr", "#include <stdarg.h>\n" + source + """
int calls;
void f1(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    if (va_arg(ap, void *) == nullptr) ++calls;
    va_end(ap);
}
void f2(const char *text) { if (text == nullptr) ++calls; }
void f3(const char *first, ...) {
    va_list ap; va_start(ap, first);
    const char *second = va_arg(ap, const char *);
    if (second[0] == 'y' && va_arg(ap, void *) == nullptr) ++calls;
    va_end(ap);
}
int main() { f(); return calls != 7; }
"""


directory = sources / "strict"
directory.mkdir(exist_ok=True)
results = {}
failures = []
for path, change, text in controls():
    if path not in survey["files"]:
        raise ValueError(f"control missing original survey result: {path}")
    source = directory / Path(path).name
    source.write_text(text)
    runs = {}
    results[path] = dict(change=change, runs=runs)
    for label, compiler in compilers.items():
        flags = ["-pedantic-errors"] if label in ("g++", "clang++") else [
            "-I", root / "libcxx/include", "-I", root / "include"]
        program = directory / f"{source.stem}-{label}"
        p = subprocess.run([compiler, "-std=c++17", *flags, source, "-o", program],
                           timeout=15, capture_output=True, text=True)
        code = subprocess.run([program], timeout=5).returncode if p.returncode == 0 else None
        runs[label] = dict(compile=p.returncode, execute=code, diagnostic=p.stderr[:600])
        print("Portable control", path, label, p.returncode, code, flush=True)
        if code != 0:
            print(p.stderr[:800], flush=True)
            failures.append((path, label))
report = dict(revision=survey["revision"], commit=os.environ.get("GITHUB_SHA"),
              original_strict=strict, portable_controls=results)
(out / "gcc-strict.json").write_text(json.dumps(report, indent=2) + "\n")
if failures:
    raise SystemExit(f"portable control failures: {failures}")
