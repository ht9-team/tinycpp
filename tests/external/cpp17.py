"""Compare acceptance of pinned GCC C++17 sources and execute selected runtime regressions."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
import os
import re
import signal
from pathlib import Path
import subprocess
import time
import urllib.request

revision = "04696df09633baf97cdbbdd6e9929b9d472161d3"
GCC_SOURCE_URL = f"https://raw.githubusercontent.com/gcc-mirror/gcc/{revision}/gcc/testsuite/g++.dg/"
cases = ["auto1", "bool-increment1", "cplusplus", "cplusplus_1z", "static_assert-nomsg",
         "range-for1", "fallthrough1", "fallthrough2"]
for group, first, last in [("decomp", 1, 59), ("constexpr-if", 1, 38),
                           ("init-statement", 1, 10), ("eval-order", 2, 11)]:
    cases.extend(f"{group}{i}" for i in range(first, last + 1))
if len(set(cases)) != 125 or len(cases) != 125:
    raise RuntimeError("unexpected GCC cpp1z manifest")

root = Path.cwd()
sources = root / "build/gcc-cases"
compilers = ["g++", "clang++", root / "build/plain/tcpp", root / "build/standalone/tcpp2"]
storage_suites = [
    ("cpp1y", ["sized-dealloc1", "sized-dealloc2", "feat-sized-dealloc"], "sized-deallocation.json"),
    ("cpp1z", [f"aligned-new{i}" for i in (1, 2, 5, 6, 7)], "aligned-new.json"),
]
storage_files = {f"{name}.C" for _, names, _ in storage_suites for name in names}


def compiler_flags(index, name):
    flags = ["-std=c++17"]
    if name in storage_files:
        # Clang does not enable the C++14 sized operators by default.
        # Use the same declarations for the survey and the executable.
        if index < 2:
            flags += ["-fsized-deallocation"]
        else:
            flags += ["-I", root / "libcxx/include", "-I", root / "include"]
    if index >= 2 and name in {"init-statement6.C", "nullptr13.C", "nullptr23.C", "new5.C", "new11.C"}:
        flags += ["-I", root / "libcxx/include", "-I", root / "include"]
    if index >= 2 and name in {"inh-ctor6.C", "eval-order2.C", "udlit-raw-op.C", "nullptr20.C", "virtual8.C"}:
        flags += ["-I", root / "include", "-I", root / "libcxx/include", "-DTCPP_FREESTANDING"]
    if index >= 2 and (name.startswith(("udlit-", "constexpr-initlist", "typeid", "nsdmi12")) or
                       name in {"initlist-eh1.C", "ref-qual19.C", "ref-qual20.C", "utf8.C", "alignof7.C", "alignof8.C", "fold1.C", "lambda-init5.C", "lambda-init8.C", "class-deduction15.C",
                                "class-deduction16.C", "class-deduction17.C", "decomp12.C", "decomp17.C", "decomp23.C", "decomp29.C"}):
        flags += ["-I", root / "libcxx/include"]
    if index >= 2 and name in {"thunk1.C", "thunk7.C", "udlit-addr.C", "udlit-args2.C", "alignof7.C", "alignof8.C", "typeid9.C"}:
        flags += ["-I", root / "include"]
    return flags


# Keep execution evidence separate from syntax acceptance. Persist partial
# results too, so the always-upload step can show a failed build or timeout.
runtime = {}
syntax = {}
syntax_exits = {}
tiny_accepted = set()
labels = ["g++", "clang++", "plain", "standalone"]
runtime_path = root / "build/comparison/gcc-runtime.json"


def exercise(index, name, program, source, extra=(), skip=False):
    case = f"{source.parent.relative_to(sources).as_posix()}/{name}"
    row = runtime.setdefault(case, {})
    label = labels[index]
    if label in row:
        raise RuntimeError(f"duplicate execution of {case} with {label}")
    result = row[label] = dict(inputs=[p.name for p in (source, *extra)])
    try:
        if skip:
            if index >= 2 or syntax_exits[case][index] != 1:
                raise RuntimeError(f"invalid reference rejection for {case} with {label}")
            result["status"] = "reference-rejected"
            result["syntax_exit"] = syntax_exits[case][index]
            return
        cmd = [compilers[index], *compiler_flags(index, name), source, *extra, "-o", program]
        result["status"] = "compile-failed"
        result["compile"] = subprocess.run(cmd, timeout=10, check=True).returncode
        result["status"] = "run-failed"
        # forw_enum14 returns the value of its class enumerator.
        expected = 12 if case == "cpp0x/forw_enum14.C" else 0
        result["expected_exit"] = expected
        result["exit"] = subprocess.run([program], timeout=5).returncode
        if case == "cpp0x/move-return3.C" and label == "clang++" and result["exit"] == 93:
            result["status"] = "reference-const-copy"
            print("Clang selected X(const T &) in move-return3.C", flush=True)
            return
        if result["exit"] != expected:
            raise subprocess.CalledProcessError(result["exit"], [program])
        result["status"] = "passed"
    except subprocess.CalledProcessError as exc:
        result["compile" if result["status"] == "compile-failed" else "exit"] = exc.returncode
        # The original DR 1697 fixture uses __builtin_abort for its order
        # assertions. Report this exact Clang divergence, never a TinyCPP failure.
        if (case == "cpp1z/elide2.C" and label == "clang++" and
                result["status"] == "run-failed" and exc.returncode == -signal.SIGABRT):
            result["status"] = "reference-aborted"
            print("Clang DR 1697 runtime assertion failed", flush=True)
            return
        raise
    except subprocess.TimeoutExpired:
        result["status"] = result["status"].replace("failed", "timeout")
        raise
    finally:
        report = dict(revision=revision, commit=os.environ.get("GITHUB_SHA"), results=runtime)
        runtime_path.write_text(json.dumps(report, indent=2) + "\n")


def inspect(checkout, name):
    src = checkout / (name + ".C")
    accepted, details, exits = [], [], []
    try:
        for i in range(4):
            try:
                with urllib.request.urlopen(GCC_SOURCE_URL + src.relative_to(sources).as_posix(), timeout=15) as response:
                    data = response.read()
                if not data.strip() or b"<html" in data[:100].lower():
                    raise ValueError("unexpected response")
                src.write_bytes(data)
                break
            except OSError:
                if i == 3:
                    raise
                time.sleep(1 << i)
        for index, compiler in enumerate(compilers):
            cmd = [compiler, *compiler_flags(index, src.name), "-fsyntax-only"]
            if index < 2:
                cmd += ["-pedantic-errors", "-w"]
            p = subprocess.run([*cmd, src.name], cwd=checkout, timeout=10, capture_output=True,
                               stdin=subprocess.DEVNULL, env={"PATH": "/usr/bin:/bin", "LC_ALL": "C"})
            exits.append(p.returncode)
            msg = p.stderr.decode(errors="replace")
            details.append(msg.splitlines()[0][:300] if msg else "")
            if p.returncode not in (0, 1) or (p.returncode and index >= 2 and "[ERROR]" not in msg):
                raise RuntimeError(f"{compiler} returned {p.returncode}: {msg[:200]}")
            accepted.append(p.returncode == 0)
        gcc, clang, host, own = accepted
        if host != own:
            status = "self-host-disagreement"
        elif gcc != clang:
            status = "reference-disagreement"
        elif gcc:
            status = "accepted" if own else "unsupported"
        else:
            status = "unexpected-accept" if own else "all-rejected"
    except (ValueError, OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        status = "error"
        details.append(str(exc))
    return dict(name=src.name, status=status, accepted=accepted, diagnostics=details, exits=exits)


def survey(suite, cases, report, includes=()):
    checkout = sources / suite
    checkout.mkdir(parents=True, exist_ok=True)
    # Compile any original sources included by their siblings first. This
    # also ensures that the dependent probes see the same pinned contents.
    rows = [inspect(checkout, name) for name in includes]
    with ThreadPoolExecutor(max_workers=5) as pool:
        rows.extend(pool.map(lambda name: inspect(checkout, name), cases))
    for row in rows:
        key = f"{suite}/{row['name']}"
        if key in syntax:
            raise RuntimeError(f"duplicate syntax input {key}")
        syntax[key] = row["status"]
        syntax_exits[key] = row["exits"]
        if row["accepted"][2:] == [True, True]:
            tiny_accepted.add(key)
    counts = Counter(row["status"] for row in rows)
    result = dict(revision=revision, compilers=["g++", "clang++", "plain", "standalone"], results=rows)
    out = root / "build/comparison"
    out.mkdir(exist_ok=True)
    (out / report).write_text(json.dumps(result, indent=2) + "\n")
    label = {"decltype.json": "cpp0x decltype",
             "destructor-noexcept.json": "cpp0x implicit destructor exception specifications",
             "function-try.json": "eh function try blocks and exception destruction",
             "constructor-noexcept.json": "cpp0x defaulted constructors and argument construction",
             "implicit-constructors.json": "eh implicit constructor exception propagation",
             "partial-construction.json": "eh aggregate and array construction rollback",
             "local-guard.json": "abi local static object identity",
             "local-cleanup.json": "init local and global static destruction",
             "local-private.json": "warn private local static construction and retry",
             "local-lambda.json": "cpp1y generic lambdas reading local statics",
             "local-invalid.json": "other invalid block-scope static declaration",
             "sized-deallocation.json": "cpp1y sized deallocation",
             "aligned-new.json": "cpp1z aligned allocation",
             "constructor-paths.json": "cpp1z inherited constructor paths",
             "inherited-constructors.json": "cpp0x inherited constructors",
             "member-pointers.json": "cpp0x member pointers", "nullptr.json": "cpp0x nullptr", "constant-addresses.json": "cpp0x constant addresses and objects",
             "delegating.json": "cpp0x constexpr delegating constructors",
             "constexpr-arrays.json": "cpp0x constexpr arrays and pointers",
             "enum-forward.json": "cpp0x enum forward declarations",
             "enum-init.json": "cpp1z enum initialization", "scoped-enums.json": "cpp0x enumerations",
             "unions.json": "cpp0x constexpr unions", "members.json": "cpp0x default member initializers", "typeid.json": "rtti typeid", "dynamic.json": "rtti dynamic_cast",
             "covariant.json": "inherit covariant returns and thunks",
             "overrides.json": "cpp0x override and virtual", "virtual.json": "inherit virtual",
             "alignment.json": "cpp0x alignment", "noexcept.json": "cpp1z exception specifications", "namespaces.json": "cpp1z namespaces and using", "deduction.json": "cpp1z class deduction", "initlists.json": "cpp0x constexpr initializer lists", "folds.json": "cpp1z folds", "variadic.json": "cpp0x variadic", "lambda-this.json": "cpp1z this capture",
             "nontype-auto.json": "cpp1z nontype-auto", "elision.json": "cpp1z copy elision"}.get(report, suite)
    print("GCC", label, len(rows), dict(counts))
    for status in sorted(counts):
        print(status, " ".join(r["name"] for r in rows if r["status"] == status))
    for row in rows:
        if row["status"] in ("error", "self-host-disagreement", "unsupported"):
            print(row["name"], row["diagnostics"][-1])
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
        print(f"\n### GCC {label} syntax survey\n", file=summary)
        print("Acceptance only. Shared rejections do not establish diagnostic correctness.\n", file=summary)
        print("| Classification | Files |\n|---|---:|", file=summary)
        for key, value in sorted(counts.items()):
            print(f"| {key} | {value} |", file=summary)
        print(f"| Total | {len(rows)} |", file=summary)
    if counts["unexpected-accept"]:
        raise SystemExit(f"Both references reject a source accepted by TinyCPP, see {report}")
    if counts["error"] or counts["self-host-disagreement"]:
        raise SystemExit(f"Incomplete or inconsistent C++17 survey, see {report}")
    return rows


# Keep each upstream file intact. The drivers instantiate otherwise
# dormant templates and use the types from unevaluated expressions.
query_drivers = {
    "decltype-bitfield2": None,
    "decltype-call4": """template<class F> F C<F>::fast(long i) const { return F(i+2); }
        int main(){C<int> c{}; return c[40]!=42;}""",
    "decltype-call5": "int main(){h x=e|f|g; return sizeof(x)!=sizeof(b);}",
    "decltype-mem-initializer1": "int main(){B obj; A *p=&obj; return p==nullptr;}",
    "decltype-nonstatic1": """int main(){
        coordinate_matrix::value_type5 n=42;
        coordinate_matrix::value_type2 item{n}; return item.column_id!=42;}""",
    "decltype-refbug": """int storage=42; int &&f(){return static_cast<int&&>(storage);}
        int main(){decltype(f()) r=f(); return &r!=&storage;}""",
    "decltype11": "int main(){A<1> a{}; a.foo(); return a.i!=0;}",
    "decltype18": "int main(){X<bool> *p=&x; return p!=&x;}",
    "decltype20": "int main(){foo<42>(); return 0;}",
    "decltype24": "int main(){broken<int>::gcc_crashes_here n=42; return n!=42;}",
    "decltype30": "int main(){C c{}; c.member=42; c.method(); return c.member!=42;}",
    "decltype46": "int main(){foobar<int>(); return 0;}",
    "decltype49": "int main(){A a{42}; return a.*ipm!=42 || sizeof(x2)!=1;}",
    "decltype51": "int main(){A a; a.g(); return 0;}",
}
query_invalid = {"decltype-call1", "decltype2", "decltype3", "decltype4", "decltype9", "decltype10",
                 "decltype21", "decltype31", "decltype37", "decltype50"}
query_rows = survey("cpp0x", sorted(set(query_drivers) | query_invalid), "decltype.json")
checkout = sources / "cpp0x"
query_errors = []
for row in query_rows:
    name = row["name"]
    key = name[:-2]
    if row["status"] != ("all-rejected" if key in query_invalid else "accepted"):
        query_errors.append(row)
        continue
    if key in query_invalid:
        # Require the valid prefix to stand on its own, then add exactly
        # the first offending declaration. Keep the original survey intact.
        if key in ("decltype2", "decltype21"):
            marker = "decltype(bar) z;" if key == "decltype2" else "decltype(f())::t t2;"
            before, found, _ = (checkout / name).read_text().partition(marker)
            if not found:
                raise SystemExit(f"missing diagnostic boundary in {name}")
            line = before.count("\n") + 1
            reason = "overload" if key == "decltype2" else "not a class"
            for label, message in zip(labels[2:], row["diagnostics"][2:]):
                if f"{name}:{line}:" not in message or reason not in message:
                    query_errors.append(f"{name} expected line {line} from {label}: {message}")
            for suffix, end, expected in (("prefix", "", 0), ("first-error", marker, 1)):
                probe = checkout / f"{suffix}-{name}"
                probe.write_text(before + end + "\n")
                for i, compiler in enumerate(compilers):
                    flags = ["-pedantic-errors"] if i < 2 else []
                    p = subprocess.run([compiler, "-std=c++17", *flags, "-fsyntax-only", probe],
                                       capture_output=True, text=True, timeout=10)
                    print("GCC decltype boundary", name, suffix, labels[i], p.returncode,
                          p.stderr.strip()[:250], flush=True)
                    if (p.returncode != expected or (expected and f"{probe.name}:{line}:" not in p.stderr)
                            or (i >= 2 and expected and ("[ERROR]" not in p.stderr or reason not in p.stderr))):
                        query_errors.append(f"{name} {suffix} {labels[i]}: {p.returncode} {p.stderr[:250]}")
        continue
    source = checkout / name
    body = query_drivers[key]
    if body:
        source = checkout / f"driver-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        try:
            exercise(i, name, checkout / f"query-{key}-{i}", source)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
            query_errors.append(f"{name} {labels[i]}: {exc}")
    print("GCC decltype runtime", name, [r["status"] for r in runtime[f"cpp0x/{name}"].values()], flush=True)
if query_errors:
    raise SystemExit(f"unexpected decltype results: {query_errors}")

# Exercise the original main functions, plus small drivers for compile-only
# cases. Definitions supplied by the drivers make the selected C2 call visible.
inherited_drivers = {
    4: """int total;
          B1::B1(int n) { total += n; }
          B2::B2(int n, int m) { total += n + m; }
          int main() { return total != 52; }""",
    6: "int value; A::A(int n) { value = n; } int main() { return value != 42; }",
    12: None, 14: "int main() { B b{}; return 0; }", 16: None,
    20: "int main() { B local(moveonly{}); return 0; }",
    21: None, 23: None,
}
inherited_invalid = {5, 8, 9, 13, 15}
inherited_rows = survey("cpp0x", [f"inh-ctor{i}" for i in sorted(set(inherited_drivers) | inherited_invalid)],
                        "inherited-constructors.json")
checkout = sources / "cpp0x"
for row in inherited_rows:
    name = row["name"]
    number = int(name[8:-2])
    expected = "all-rejected" if number in inherited_invalid else "accepted"
    if row["status"] != expected:
        raise SystemExit(f"unexpected inherited constructor result: {row}")
    if number in inherited_invalid:
        continue
    source = checkout / name
    body = inherited_drivers[number]
    if body:
        source = checkout / f"driver-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        extra = [root / "libc/linux.cpp"] if number == 6 and i >= 2 else []
        exercise(i, name, checkout / f"inherit-ctor-{number}-{i}", source, extra)
    print("GCC inherited constructor runtime OK", name, flush=True)

# C++17 P0136 examples include a virtual base behind a deleted default
# constructor, several routes to distinct subobjects, and base copies.
# Case 31 only declares the source of a copy, so keep it syntax-only.
path_drivers = {
    23: """int calls; W::W(int n) { calls += n + 1; }
           int main() { Z local(40); return calls != 42; }""",
    25: """int sequence; M::M() { sequence = sequence * 10 + 2; }
           M::M(int n) { sequence = sequence * 10 + n + 1; }
           int main() { return sequence != 12; }""",
    27: """int total; A::A(int n) { total += n; } B::B() : A(41) {}
           int main() { return total != 42; }""",
    28: """int calls; V::V(int n) { calls += n + 1; }
           int main() { X local(40); return calls != 42; }""",
    33: None,
    34: "int value; A::A(int x) { value = x; } int main() { f(); return value != 42; }",
    37: None, 38: None,
    39: """int total; A::A() { ++total; } A::A(int n) { total += n; }
           B::B() { total += 2; } B::B(void *p) { if (!p) total += 3; }
           int main() { return total != 48; }""",
}
path_invalid = {1, 22, 24, 30, 32}
path_rows = survey("cpp1z", [f"inh-ctor{i}" for i in sorted(set(path_drivers) | path_invalid | {31})],
                   "constructor-paths.json")
checkout = sources / "cpp1z"
for row in path_rows:
    name = row["name"]
    number = int(name[8:-2])
    # The GCC test requires an ambiguity. Clang can accept the conversion
    # to short over the inherited double overload. Preserve that difference.
    if number == 30:
        if row["exits"] not in ([1, 0, 1, 1], [1, 1, 1, 1]) or not all(
                "ambiguous overload" in msg for msg in row["diagnostics"][2:]):
            raise SystemExit(f"unexpected inherited conversion ranking: {row}")
        continue
    expected = "all-rejected" if number in path_invalid else "accepted"
    if row["status"] != expected:
        raise SystemExit(f"unexpected C++17 constructor path result: {row}")
    if number not in path_drivers:
        continue
    source = checkout / name
    body = path_drivers[number]
    if body:
        source = checkout / f"driver-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"constructor-path-{number}-{i}", source)
    print("GCC constructor path runtime OK", name, flush=True)

# alignof8 includes alignof7, which must already be present during inspection.
alignment_cases = [f"alignas{i}" for i in range(1, 21)] + ["alignof"] + [
    f"alignof{i}" for i in range(2, 9) if i != 7]
alignment_rows = survey("cpp0x", alignment_cases, "alignment.json", includes=("alignof7",))
alignment_drivers = {
    "alignof.C": None,
    "alignof4.C": None,
    "alignof5.C": "int main(){return c != 4 || reinterpret_cast<unsigned long>(&d) % c != 0;}",
    "alignas5.C": """int main(){
        InstDerived<long> other;
        return sizeof(dx)!=16 || alignof(InstDerived<long>)!=8 || sizeof(other)!=32 ||
            reinterpret_cast<unsigned long>(dx.c)%4 || reinterpret_cast<unsigned long>(other.d)%8;
    }""",
    "alignas14.C": "int main(){A<char,double> b; return sizeof(a) != 1 || alignof(decltype(b)) != 8;}",
    "alignas17.C": """int calls, failures;
        void g(int &x) {
            if (reinterpret_cast<unsigned long>(&x) % 128) ++failures;
            x = ++calls;
        }
        int main(){f0(); f1(); f1(); return failures || calls != 3;}""",
    "alignas19.C": "int main(){S s{}; s.fn(); return sizeof(S) != 8 || alignof(S) != 8;}",
}
checkout = sources / "cpp0x"
for row in alignment_rows:
    name = row["name"]
    if name in {"alignas6.C", "alignas8.C", "alignas9.C", "alignas10.C", "alignas11.C",
                "alignas12.C", "alignas13.C", "alignas20.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"expected invalid alignment case: {row}")
    if name == "alignas10.C" and not all("mismatched alignment pack lengths" in d
                                         for d in row["diagnostics"][2:]):
        raise SystemExit(f"missing alignment pack diagnostic: {row}")
    # The survey suppresses warnings, including some references' extension
    # diagnostics. The strict TinyCPP type-only rule also has local fixtures.
    if name in {"alignof2.C", "alignof3.C"} and any(row["accepted"][2:]):
        raise SystemExit(f"invalid alignof accepted: {row}")
    if name not in alignment_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost alignment coverage: {row}")
    source = checkout / name
    body = alignment_drivers[name]
    if body:
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"alignment-{name}-{i}", source)
    print("GCC cpp0x alignment runtime OK", name, flush=True)

# Replay the original GCC files under C++17. The feature macro probe has
# no entry point. The invalid placement form must fail for the right reason.
storage_errors = []
for suite, names, report in storage_suites:
    checkout = sources / suite
    for row in survey(suite, names, report):
        name = row["name"]
        if name == "sized-dealloc2.C":
            if row["status"] != "all-rejected" or not all(
                    "placement new selects a usual sized deallocation function" in d
                    for d in row["diagnostics"][2:]):
                storage_errors.append(f"expected usual delete in placement cleanup: {row}")
            continue
        if row["status"] != "accepted":
            storage_errors.append(f"unexpected allocation rejection: {row}")
            continue
        if name == "feat-sized-dealloc.C":
            continue
        for i, label in enumerate(labels):
            try:
                exercise(i, name, checkout / f"storage-{name}-{i}", checkout / name)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
                storage_errors.append(f"{suite}/{name} {label}: {exc}")
        print("GCC allocation runtime", name,
              [r["status"] for r in runtime[f"{suite}/{name}"].values()], flush=True)
if storage_errors:
    raise SystemExit(f"unexpected allocation results: {storage_errors}")

# Include both successful and invalid declarations from the same consecutive
# ranges. Only add runtime drivers where ownership can be recovered and released.
allocation_cases = [f"new{i}" for i in range(1, 17)] + [f"delete{i}" for i in range(1, 6)]
allocation_rows = survey("init", allocation_cases, "allocation.json")
for row in allocation_rows:
    if row["name"] in {"delete1.C", "delete2.C", "new1.C", "new2.C", "new3.C", "new4.C", "new5.C", "new11.C", "new8.C", "new9.C", "new10.C", "new12.C", "new14.C", "new15.C", "new16.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost new-expression coverage: {row}")
    if row["name"] in {"new7.C", "delete3.C", "delete4.C", "delete5.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid allocation declaration not rejected: {row}")
checkout = sources / "init"
for name in ("new16.C", "new5.C", "new11.C", "delete2.C"):
    source = checkout / name
    if name == "new11.C":
        # The upstream entry intentionally discards the pointer. Give its
        # single scalar allocation static storage without changing the case.
        source = checkout / "execute-new11.C"
        source.write_text('alignas(16) unsigned char cell[64];\n'
                          'void *operator new(unsigned long n){if(n>64)__builtin_abort();return cell;}\n'
                          '#include "new11.C"\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"allocation-{name}-{i}", source)
    print("GCC init runtime OK", name, flush=True)
for name, setup, body in [
        ("delete1.C", "class C { public: int value; };",
         "C *p = new C[3](); p[2].value=42; foo(p); foo(nullptr); return 0;"),
        ("new1.C", "int calls; void *bar::operator new(size_t size, void *p) {"
                   "if(size==sizeof(bar) && p) ++calls; return p;}",
         "foo f; f.mem(); return calls!=1;"),
        ("new8.C", "alignas(16) unsigned char storage[64]; int stage;"
                   "void *d0_Unknown_Object::operator new(size_t bytes, size_t n, Refcount_Type t) {"
                   "if(bytes==sizeof(d0_Unknown_Object) && n==10 && t==NO_REFCOUNT) stage=1; return storage;}"
                   "void d0_Unknown_Object::operator delete(void*, size_t, Refcount_Type) {}"
                   "d0_Unknown_Object::d0_Unknown_Object(){ if(stage==1) stage=2; }",
         "make(); return stage!=2;"),
        ("new3.C", "", "if (!A::p) return 1; *A::p = 42; int x = *A::p; delete[] A::p; return x != 42;"),
        ("new4.C", "", "if (!x) return 1; int sum = x[0] + x[1]; delete[] x; return sum;")]:
    driver = checkout / f"execute-{name}"
    driver.write_text(f'#include "{name}"\n{setup}\nint main() {{ {body} }}\n')
    for i, compiler in enumerate(compilers):
        exercise(i, name, checkout / f"init-{name}-{i}", driver)
    print("GCC init runtime OK", name, flush=True)

# Keep original access and using-declaration regressions untouched.
inheritance_cases = [f"access{i}" for i in range(1, 10)] + ["protected1"] + [
    f"using{i}" for i in range(1, 9)]
inheritance = survey("inherit", inheritance_cases, "inheritance.json")
for row in inheritance:
    if row["name"] in {"access1.C", "access3.C", "access4.C", "access7.C", "access9.C", "protected1.C", "using1.C", "using7.C", "using8.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost inherited member lookup: {row}")
    if row["name"] in {"access2.C", "access6.C", "using4.C", "using5.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid inherited member access: {row}")
checkout = sources / "inherit"
for name, body in [
        ("access1.C", "int main(){ C c; c.i=42; c.f(); return c.i; }"),
        ("access3.C", "int main(){ __debug_alloc<__new_alloc>::allocate(); return 0; }"),
        ("access4.C", "int calls; int Container::Count(){return ++calls;} "
                      "int main(){ INetContentTypeParameterList x; x.Clear(); return calls!=1; }"),
        ("access7.C", "int calls; void B::f(){++calls;} int main(){ h(); return calls!=1; }"),
        ("access9.C", "int BaseClass::x=3; int main(){ DerivedB b; return 0; }"),
        ("protected1.C", "int main(){ A<int> x{}; A<H> y{}; return !(x == y); }"),
        ("using1.C", None),
        ("using8.C", "int calls; template<class U> void D::doIt(S<U>&){++calls;} "
                     "int main(){ D d; B::S<int> a; D::S<long> b; d.doIt(a); d.doIt(b); return calls!=2; }")]:
    source = checkout / name
    if body:
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i, compiler in enumerate(compilers):
        exercise(i, name, checkout / f"inherit-{name}-{i}", source)
    print("GCC inherit runtime OK", name, flush=True)

# Run all sources in C++17 mode. The original C++11-specific warnings in
# nested-namespace-def2/3 are not expected in this mode.
namespace_cases = ([f"nested-namespace-def{i}" for i in range(1, 4)] +
                   [f"using{i}" for i in range(1, 10)] +
                   [f"using-variadic{i}" for i in ("1", "1a", "1b", "1c", "2", "3")])
namespace_rows = survey("cpp1z", namespace_cases, "namespaces.json")
for row in namespace_rows:
    if row["name"] in {"nested-namespace-def2.C", "nested-namespace-def3.C", "using2.C", "using4.C", "using7.C", "using8.C", "using-variadic3.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost namespace or pack using declaration: {row}")
    if row["name"] in {"nested-namespace-def1.C", "using3.C", "using6.C", "using9.C",
                       "using-variadic1.C", "using-variadic1a.C", "using-variadic1b.C",
                       "using-variadic1c.C", "using-variadic2.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid namespace or using declaration: {row}")
checkout = sources / "cpp1z"
driver = checkout / "using-conversions.cpp"
driver.write_bytes(Path(__file__).with_name(driver.name).read_bytes())
for i in range(len(compilers)):
    exercise(i, "using-variadic3.C", checkout / f"using-conversions-{i}", driver)
print("GCC cpp1z runtime OK using-variadic3.C", flush=True)
driver = checkout / "exercise-using2.cpp"
driver.write_text('#include "using2.C"\nint calls; void A::f(){++calls;} '
                  'void B::f(int n){if(n!=42 || calls!=1) __builtin_abort();}\n')
for i in range(len(compilers)):
    exercise(i, "using2.C", checkout / f"using-pack-{i}", driver)
print("GCC cpp1z runtime OK using2.C", flush=True)
driver = checkout / "exercise-using4.cpp"
driver.write_text('#include "using4.C"\nint main(){ C<B> c; c.f(); C<B>::type n=42; '
                  'int *p=&n; return *p!=42; }\n')
for i in range(len(compilers)):
    exercise(i, "using4.C", checkout / f"using-type-{i}", driver)
print("GCC cpp1z runtime OK using4.C", flush=True)
driver = checkout / "exercise-using7.cpp"
driver.write_text('#include "using7.C"\nint total; void add(int n) noexcept {total+=n;} '
                  'void tick() noexcept {++total;} int main(){S<true>::T1 a=tick; S<false>::T2 b=add; '
                  'S<true>::U5 *c=add; static_assert(noexcept(a()) && noexcept(b(1)) && noexcept(c(1))); '
                  'a(); b(20); c(21); return total!=42;}\n')
for i in range(len(compilers)):
    exercise(i, "using7.C", checkout / f"using-noexcept-{i}", driver)
print("GCC cpp1z runtime OK using7.C", flush=True)
driver = checkout / "exercise-using8.cpp"
driver.write_text('#include "using8.C"\nint safe(int x) noexcept {return x+1;} int plain(int x){return x+2;} '
                  'int main(){overload<decltype(safe)>::signature_t *a=safe; '
                  'overload<decltype(plain)>::signature_t *b=plain; '
                  'static_assert(noexcept(a(1)) && !noexcept(b(1))); return a(41)!=42 || b(40)!=42;}\n')
for i in range(len(compilers)):
    exercise(i, "using8.C", checkout / f"using-signature-{i}", driver)
print("GCC cpp1z runtime OK using8.C", flush=True)

# GCC has no #10 at this revision. #19 needs an auxiliary header.
# Both #11 files are checked as C++17 inputs, without C++14 warning flags.
exception_cases = [f"noexcept-type{i}" for i in range(1, 28) if i not in {10, 19}]
exception_cases.append("noexcept-type11a")
exception_rows = survey("cpp1z", exception_cases, "noexcept.json")
for row in exception_rows:
    if row["name"] in {"noexcept-type2.C", "noexcept-type5.C", "noexcept-type11.C", "noexcept-type11a.C",
                       "noexcept-type12.C", "noexcept-type13.C", "noexcept-type15.C", "noexcept-type16.C", "noexcept-type18.C",
                       "noexcept-type17.C", "noexcept-type22.C", "noexcept-type24.C", "noexcept-type25.C", "noexcept-type26.C", "noexcept-type27.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost exception specification: {row}")
    if row["name"] in {"noexcept-type1.C", "noexcept-type3.C", "noexcept-type4.C", "noexcept-type6.C",
                       "noexcept-type7.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid exception specification: {row}")
exception_drivers = {
    2: 'int main(){ A<f> *x=&b; static_assert(p==&f); p(); return x!=&b; }',
    12: 'void g(int) {} void h(int) noexcept {}',
    13: 'int main(){ static_assert(noexcept(foo())); baz(); decl(); }',
    15: 'int main(){ return foo<int()>::value || !foo<int() noexcept>::value; }',
    24: 'int main(){Class c;return c.address();}',
    26: 'template<class U> void f(...) {}',
    25: 'void f() noexcept {} void g() {} int main(){return !h(f) || h(g);}',
    22: 'int calls; void t() noexcept { ++calls; } '
        'int main(){static_assert(noexcept(t())); t(); return calls!=1;}',
}
for number in (2, 5, 8, 12, 13, 15, 16, 17, 18, 22, 24, 25, 26, 27):
    name = f"noexcept-type{number}.C"
    source = checkout / name
    if number in exception_drivers:
        source = checkout / f"exercise-noexcept-type{number}.cpp"
        source.write_text(f'#include "{name}"\n{exception_drivers[number]}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"exception-{number}-{i}", source)
    print("GCC cpp1z runtime OK", name, flush=True)

# Keep the upstream static assertions, then exercise destruction on scope
# exit. True3 deliberately throws from a non-throwing destructor, so it
# belongs only in the original unevaluated operands.
special_drivers = {
    "noexcept17": """
        int destroyed;
        True2::~True2() { ++destroyed; }
        False::~False() noexcept(false) { throw 1; }
        int main() {
            int caught = 0;
            try { A<False> x; } catch (int n) { caught += n; }
            try { B<False> x; } catch (int n) { caught += n; }
            try { C<False, True2> x; } catch (int n) { caught += n; }
            return caught != 3 || destroyed != 1;
        }""",
    "noexcept21": """
        int main() {
            int caught = 0;
            try { ExplicitA x; } catch (int n) { caught += n; }
            try { ExplicitB x; } catch (int n) { caught += n; }
            try { ExplicitC x; } catch (int n) { caught += n; }
            try { ExplicitD x; } catch (int n) { caught += n; }
            ExplicitE e; ExplicitF f; ExplicitG g; ExplicitH h;
            return caught != 4;
        }""",
    # The original prvalues initialize the parameter directly in C++17.
    # An lvalue still needs the potentially throwing copy constructor.
    "noexcept23": "int main() { f(); A x; static_assert(!noexcept(a(x))); a(x); }",
    "noexcept24": "int main() { g(); A<int> x; static_assert(!noexcept(a(x))); a(x); }",
    "defaulted16": "int main() { static_assert(!noexcept(A())); A x; }",
    "defaulted43": """int main() {
            static_assert(noexcept(A()) && !noexcept(B()) && noexcept(C()));
            A x; B y; C z;
        }""",
    # get() itself can throw. Use its return type to isolate the copy
    # selected for the const member, even when the wrapper is moved.
    "defaulted36": """
        using Wrapped = decltype(get());
        void check(Wrapped &x) {
            static_assert(noexcept(Wrapped()));
            static_assert(!noexcept(Wrapped(x)));
            static_assert(!noexcept(Wrapped(static_cast<Wrapped &&>(x))));
        }""",
    "synth1": "void check(const A &x) { static_assert(!noexcept(A(x))); }",
    "synth2": "static_assert(!noexcept(bar()));",
    "array1": """
        int attempts, live, stop;
        A::A() { if (++attempts == stop) throw stop; ++live; }
        A::~A() noexcept { --live; }
        int main() {
            for (stop = 1; stop <= 11; ++stop) {
                int caught = 0;
                attempts = 0;
                try { f(); } catch (int n) { caught = n; }
                if (live || caught != (stop == 11 ? 0 : stop)) return stop;
            }
        }""",
    # Observe C++ object lifetimes independently of the upstream assembler
    # scans. Neither the guard API nor an atexit implementation is called here.
    "guard3": """
        A *first;
        int destroyed;
        A::~A() { if (this != first || ++destroyed != 1) __builtin_abort(); }
        struct Verify { ~Verify() { if (destroyed != 1) __builtin_abort(); } };
        Verify verify;
        int main() {
            first = f();
            return !first || f() != first || f() != first || destroyed;
        }""",
    "cleanup3": """
        int destroyed;
        S *low;
        S *high;
        T *objects() { static T items[2]; return items; }
        S::~S() {
            ++destroyed;
            if (this == &s) { if (destroyed != 5) __builtin_abort(); }
            else if (this == &t.s) { if (destroyed != 4) __builtin_abort(); }
            else if (this == high) { if (destroyed != 1) __builtin_abort(); }
            else if (this == low) { if (destroyed != 2) __builtin_abort(); }
            else if (destroyed != 3) __builtin_abort();
        }
        int main() {
            f();
            T *p = objects();
            low = &p[0].s;
            high = &p[1].s;
            f();
            return objects() != p || destroyed;
        }""",
    "private1": """
        int attempts, destroyed;
        A *saved;
        A::A() { if (++attempts == 1) throw 42; }
        A::~A() { if (this != saved || ++destroyed != 1) __builtin_abort(); }
        struct Verify { ~Verify() { if (destroyed != 1) __builtin_abort(); } };
        Verify verify;
        int main() {
            try { A::get_A(); return 1; }
            catch (int n) { if (n != 42 || attempts != 1 || destroyed) return 2; }
            saved = A::get_A();
            return !saved || A::get_A() != saved || attempts != 2 || destroyed;
        }""",
}
special_errors = []
for suite, names, report in [
        ("cpp0x", ["noexcept17", "noexcept21"], "destructor-noexcept.json"),
        ("eh", ["ctor-fntry1", "dtor1", "dtor4"], "function-try.json"),
        ("cpp0x", ["noexcept23", "noexcept24", "defaulted16", "defaulted25", "defaulted36", "defaulted43"],
         "constructor-noexcept.json"),
        ("eh", ["synth1", "synth2"], "implicit-constructors.json"),
        ("eh", ["partial1", "aggregate1", "aggregate2", "array1", "defarg1"], "partial-construction.json"),
        ("abi", ["guard3"], "local-guard.json"),
        ("init", ["cleanup3"], "local-cleanup.json"),
        ("warn", ["private1"], "local-private.json"),
        ("cpp1y", ["lambda-generic-static1", "lambda-generic-static2"], "local-lambda.json"),
        ("other", ["static4"], "local-invalid.json")]:
    for row in survey(suite, names, report):
        name = row["name"]
        if name == "static4.C":
            if row["status"] != "all-rejected" or not all(
                    "static4.C:5:" in msg for msg in row["diagnostics"][2:]):
                special_errors.append(row)
            continue
        if name == "dtor4.C":
            if row["status"] != "all-rejected" or not all(
                    "dtor4.C:14:" in msg and "member is private" in msg for msg in row["diagnostics"][2:]):
                special_errors.append(row)
            continue
        if name == "defaulted25.C":
            # A declared copy constructor suppresses the implicit default constructor.
            if row["status"] != "all-rejected" or not all(
                    "defaulted25.C:10:" in msg for msg in row["diagnostics"][2:]):
                special_errors.append(row)
            continue
        if row["status"] != "accepted":
            special_errors.append(row)
            continue
        source = sources / suite / name
        body = special_drivers.get(source.stem)
        if body:
            source = source.with_name(f"driver-{name}")
            source.write_text(f'#include "{name}"\n{body}\n')
        for i, compiler in enumerate(compilers):
            try:
                if name == "defaulted36.C":
                    # The original main is empty. Count this as syntax only.
                    flags = ["-pedantic-errors"] if i < 2 else []
                    subprocess.run([compiler, *compiler_flags(i, name), *flags, "-fsyntax-only", source],
                                   check=True, timeout=10)
                else:
                    exercise(i, name, source.with_name(f"run-{name}-{i}"), source)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
                special_errors.append(f"{name} {labels[i]}: {exc}")
        if name != "defaulted36.C":
            print("GCC special member runtime", name, [r["status"] for r in runtime[f"{suite}/{name}"].values()], flush=True)
if special_errors:
    raise SystemExit(f"unexpected special member exception results: {special_errors}")

deduction = survey("cpp1z", [f"class-deduction{i}" for i in range(1, 31)], "deduction.json")
for i, row in enumerate(deduction, 1):
    if i in {1, 2, 3, 4, 5, 6, 12, 13, 15, 16, 17, 18, 19, 20, 24, 25, 27, 29, 30} and row["status"] != "accepted":
        raise SystemExit(f"lost class template deduction: {row}")
    if i in {7, 8, 10, 11, 23, 28} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid deduction guide accepted: {row}")
checkout = sources / "cpp1z"
deduction_drivers = {
    20: "int main(){ f(); g(); }",
    27: "int main(){ S x(42); S<int> *p=&x; return p!=&x; }",
    29: "int main(){ A<int> *p=&a; return p!=&a; }",
    30: "int main(){ A<void> *p=&a; A<void> *q=&a2; return p==q; }",
}
for number in (5, 6, 15, 16, 18, 19, *deduction_drivers):
    name = f"class-deduction{number}.C"
    source = checkout / name
    if number in deduction_drivers:
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{deduction_drivers[number]}\n')
    if number in (5, 6):
        source = checkout / f"execute-{name}"
        original = "a1" if number == 5 else "b"
        source.write_text(f'#include "{name}"\nint main(){{ A<int> *p=&a; {original}.i=42; return p->i; }}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"deduce-{number}-{i}", source)
    print("GCC cpp1z deduction runtime OK", name, flush=True)

variadic_cases = [f"variadic{i}" for i in range(1, 21)] + [
    f"variadic-sizeof{i}" for i in (1, 2, 3, 4, "4a")] + [
    "variadic-empty1", "variadic-init", "variadic-init2", "variadic-value1", "constexpr-variadic", "variadic-explicit1", "variadic-explicit2"]
variadic_rows = survey("cpp0x", variadic_cases, "variadic.json")
for row in variadic_rows:
    name = row["name"]
    if name in {"variadic-init.C", "variadic-init2.C", "variadic-value1.C", "constexpr-variadic.C", "variadic1.C", "variadic3.C", "variadic4.C", "variadic5.C", "variadic6.C", "variadic7.C", "variadic8.C", "variadic9.C",
                "variadic18.C", "variadic19.C", "variadic-sizeof1.C", "variadic12.C", "variadic13.C", "variadic14.C", "variadic15.C", "variadic16.C", "variadic17.C", "variadic-sizeof4.C", "variadic-sizeof4a.C", "variadic11.C", "variadic-sizeof2.C", "variadic-sizeof3.C", "variadic-explicit2.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost variadic coverage for {name}: {row['diagnostics']}")
    if name == "variadic2.C" and row["status"] != "all-rejected":
        raise SystemExit(f"expected rejection of invalid pack declarations in {name}")


checkout = sources / "cpp0x"
for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-variadic.C", checkout / f"variadic-{i}", checkout / "constexpr-variadic.C")
print("GCC cpp0x runtime OK constexpr-variadic.C", flush=True)
for name in ("variadic-init.C", "variadic-init2.C", "variadic-value1.C"):
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"{name}-{i}", checkout / name)
    print("GCC cpp0x runtime OK", name, flush=True)
for number, driver in {
    9: "int main(){return sizeof(a0)+sizeof(a1)+sizeof(a2)+sizeof(a3)!=4*sizeof(int);}",
    12: "int main(){return sizeof(a0)+sizeof(a1)+sizeof(a2)+sizeof(a3)!=4*sizeof(int);}",
    18: "int main(){return sizeof(a0)+sizeof(a1)+sizeof(a2)+sizeof(a3)!=4*sizeof(int);}",
    19: "int main(){return sizeof(a0)+sizeof(a1)+sizeof(a2)+sizeof(a3)+sizeof(a4)!=5*sizeof(int);}",
    "-sizeof1": "int main(){return test!=1 || Foo<>::value!=0 || Foo<Bar,Bar>::value!=2;}",
    13: "int main(){return sizeof(same0)+sizeof(same1)+sizeof(same2)+sizeof(diff0)+sizeof(diff1)!=5*sizeof(int);}",
}.items():
    name = f"variadic{number}.C"
    source = checkout / f"exercise-variadic{number}.cpp"
    source.write_text(f'#include "{name}"\n{driver}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"variadic-{number}-{i}", source)
    print("GCC cpp0x runtime OK", name, flush=True)

ref_cases = [f"ref-qual{i}" for i in range(1, 22)] + [
    "ref-qual-mangle1", "ref-qual-multi-neg", "rv-cast", "rv-this", "rv-this2"]
ref_rows = survey("cpp0x", ref_cases, "references.json")
move_rows = survey("cpp0x", [f"move-return{i}" for i in range(1, 6)] + ["elision_conv"], "move-return.json")
for row in move_rows:
    if row["name"] == "move-return5.C":
        if row["accepted"][2:] != [False, False] or not all(
                "deleted function" in msg for msg in row["diagnostics"][2:]):
            raise SystemExit(f"deleted move must not fall back to a copy: {row}")
    elif row["status"] != "accepted":
        raise SystemExit(f"lost implicit move support: {row}")
rows = survey("cpp1z", cases, "cpp17.json")
fold_cases = [f"fold{i}" for i in range(1, 14)] + [
    "fold-ice1", "fold-lambda", "fold-lambda2", "fold-lambda3", "fold-lambda4", "fold-mangle"]
fold_rows = survey("cpp1z", fold_cases, "folds.json")
for row in fold_rows:
    name = row["name"]
    if name in {"fold1.C", "fold4.C", "fold5.C", "fold7.C", "fold8.C", "fold10.C", "fold11.C", "fold-ice1.C", "fold2.C", "fold-lambda.C", "fold-lambda3.C", "fold-lambda4.C", "fold-mangle.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost fold coverage for {name}")
    if name in {"fold3.C", "fold6.C"}:
        reason = "empty unary fold" if name == "fold3.C" else "expected cast-expression in fold"
        if row["status"] != "all-rejected" or not all(reason in d for d in row["diagnostics"][2:]):
            raise SystemExit(f"missing fold diagnostic for {name}: {row['diagnostics']}")


ref_diagnostics = {
    "ref-qual4.C": "invalid ref-qualifier on function",
    "ref-qual5.C": "cannot mix qualified and unqualified member overloads",
    "ref-qual-multi-neg.C": "multiple ref-qualifiers",
}
for row in ref_rows:
    name = row["name"]
    if name in {"ref-qual1.C", "ref-qual6.C", "ref-qual9.C", "ref-qual12.C", "ref-qual13.C", "ref-qual14.C", "ref-qual15.C", "ref-qual16.C", "ref-qual-mangle1.C", "ref-qual17.C", "ref-qual18.C", "ref-qual19.C", "ref-qual20.C", "ref-qual21.C", "rv-cast.C", "rv-this.C", "rv-this2.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost reference coverage for {name}")
    if name in ref_diagnostics and (row["status"] != "all-rejected" or
                                    not all(ref_diagnostics[name] in d for d in row["diagnostics"][2:])):
        raise SystemExit(f"missing ref-qualifier diagnostic for {name}")

# The original main must choose the && member. Define only that candidate
# so a reference to the competing non-member also fails at link time.
ref_driver = sources / "cpp0x" / "operator-rvalue.cpp"
ref_driver.write_text('#include "ref-qual6.C"\nint A::operator+(int n) && {return n - 42;}\n')
for i, compiler in enumerate(compilers):
    program = ref_driver.with_name(f"operator-rvalue-{i}")
    exercise(i, "ref-qual6.C", program, ref_driver)
print("GCC cpp0x runtime OK ref-qual6.C", flush=True)
ref_source = sources / "cpp0x" / "ref-qual12.C"
for i in range(len(compilers)):
    exercise(i, ref_source.name, ref_source.with_name(f"qualified-template-{i}"), ref_source)
print("GCC cpp0x runtime OK ref-qual12.C", flush=True)
# Use upstream assertions where present. Two compile-only cases have
# complete definitions and need only a caller to exercise the result.
for name in ("ref-qual19.C", "ref-qual20.C", "move-return3.C", "move-return1.C", "elision_conv.C"):
    source = sources / "cpp0x" / name
    if name in {"move-return1.C", "elision_conv.C"}:
        source = source.with_name(f"execute-{name}")
        source.write_text(f'#include "{name}"\nint main(){{f();}}\n')
    for i in range(len(compilers)):
        driver = source
        if name == "move-return3.C" and labels[i] == "clang++":
            # The upstream link test deliberately omits this constructor.
            # Make this one choice observable without ignoring linker errors.
            driver = source.with_name("observe-const-copy.C")
            driver.write_text('#include <cstdlib>\n#include "move-return3.C"\n'
                              'X::X(const T &){std::_Exit(93);}\n')
        exercise(i, name, source.with_name(f"move-{name}-{i}"), driver)
    print("GCC implicit move runtime OK", name, flush=True)
ref_source = sources / "cpp0x" / "ref-qual-mangle1.C"
for i in range(len(compilers)):
    exercise(i, ref_source.name, ref_source.with_name(f"qualified-member-{i}"), ref_source)
print("GCC cpp0x runtime OK ref-qual-mangle1.C", flush=True)
ref_driver = sources / "cpp0x" / "qualified-types.cpp"
ref_driver.write_text('#include "ref-qual13.C"\n'
                      'int main(){return !A<long(int)>::value || !A<int(char) const &>::value || '
                      '!A<void(double) const &&>::value || A<int() &>::value || A<void(*)()>::value;}\n')
for i in range(len(compilers)):
    exercise(i, "ref-qual13.C", ref_driver.with_name(f"qualified-types-{i}"), ref_driver)
print("GCC cpp0x runtime OK ref-qual13.C", flush=True)
ref_driver = sources / "cpp0x" / "qualified-members.cpp"
ref_driver.write_text('#include "ref-qual14.C"\n'
                      'struct M {}; int main(){target_class<int(M::*)()> a; '
                      'target_class<int(M::*)(int) &> b; target_class<long(M::*)() &&> c; '
                      'return sizeof(a)!=1 || sizeof(b)!=1 || sizeof(c)!=1;}\n')
for i in range(len(compilers)):
    exercise(i, "ref-qual14.C", ref_driver.with_name(f"qualified-members-{i}"), ref_driver)
print("GCC cpp0x runtime OK ref-qual14.C", flush=True)

# Keep verified C++17 milestones as per-file regressions, independent of the
# exploratory counts and of changes in acceptance elsewhere in the corpus.
required = {"auto1.C", "decomp1.C", "decomp11.C", "decomp7.C", "cplusplus.C", "cplusplus_1z.C", "decomp18.C", "decomp20.C", "decomp33.C", "decomp38.C", "decomp40.C", "decomp53.C",
            "constexpr-if2.C", "constexpr-if34.C", "constexpr-if25.C", "constexpr-if38.C", "constexpr-if3.C", "constexpr-if10.C", "constexpr-if12.C", "constexpr-if14.C", "constexpr-if19.C", "constexpr-if21.C",
            "constexpr-if29.C", "constexpr-if6.C", "constexpr-if7.C", "init-statement1.C",
            "fallthrough1.C", "fallthrough2.C", "init-statement5.C", "constexpr-if18.C",
            "init-statement3.C", "init-statement6.C", "init-statement7.C"}
runtime_cases = ["constexpr-if20.C", "constexpr-if27.C", "constexpr-if24.C", "constexpr-if35.C", "decomp9.C", "decomp58.C", "decomp36.C", "decomp57.C", "decomp12.C", "decomp27.C", "range-for1.C", "eval-order2.C", "eval-order9.C", "eval-order10.C", "eval-order11.C", "constexpr-if1.C", "constexpr-if22.C", "constexpr-if26.C", "constexpr-if37.C", "init-statement3.C", "init-statement7.C", "decomp1.C", "decomp5.C", "decomp7.C", "decomp8.C", "decomp19.C", "decomp47.C", "decomp48.C", "decomp49.C", "decomp56.C"] + [
    f"eval-order{i}.C" for i in range(3, 9)]
# init-statement6.C reads an uninitialized pointer in its lambda. Keep
# the original as a syntax probe and execute tests/libcxx/selection.cpp
# with real stdin and an initialized pointer in the library suite.
required.update(runtime_cases)
required.update({"decomp13.C", "decomp15.C", "decomp34.C", "decomp31.C", "decomp17.C", "decomp23.C", "decomp29.C"})
required.update({"constexpr-if33.C", "decomp28.C", "decomp41.C"})
limited = {f"constexpr-if{i}.C" for i in (4, 5, 8, 9)}
for row in rows:
    name = row["name"]
    if name in required and row["status"] != "accepted":
        raise SystemExit(f"lost syntax coverage for {name}")
    if name == "constexpr-if15.C" and (row["status"] != "all-rejected" or
                                      not all("overloaded function used as a condition" in d for d in row["diagnostics"][2:])):
        raise SystemExit("missing overloaded function diagnostic")
    if name == "decomp52.C" and (row["status"] != "all-rejected" or
                                  not all("structured binding conflicts with type" in d for d in row["diagnostics"][2:])):
        raise SystemExit("missing structured binding conflict diagnostic")
    if name in limited and (row["status"] != "all-rejected" or
                            not all("jump enters constexpr if" in d for d in row["diagnostics"][2:])):
        raise SystemExit(f"missing control-flow diagnostic for {name}")

# Execute unchanged standalone fixtures, including compile-only cases with main. A normal zero exit is required
# from every compiler, including the self-hosted standalone compiler.
checkout = sources / "cpp1z"
# The upstream checks are literal Itanium names. Compare full defined
# symbols, so references and substrings cannot satisfy the ABI check.
fixture = checkout / "decomp13.C"
expected = set(re.findall(r'scan-assembler "(_Z[A-Za-z0-9_]+)"', fixture.read_text()))
if len(expected) != 16:
    raise RuntimeError(f"unexpected decomp13.C symbol manifest: {sorted(expected)}")
for i in (0, 2, 3):
    obj = checkout / f"decomp13-{i}.o"
    subprocess.run([compilers[i], "-std=c++17", "-c", fixture, "-o", obj], check=True, timeout=10)
    table = subprocess.check_output(["nm", "--defined-only", obj], text=True, timeout=5)
    symbols = {line.split()[-1] for line in table.splitlines() if line.strip()}
    if expected - symbols:
        raise SystemExit(f"{labels[i]} missing binding symbols: {sorted(expected - symbols)}")
    print(f"GCC decomp13.C {labels[i]}: {len(expected)} binding symbols OK")
# The pragma names the second backing object by its exact assembler name.
for i in (2, 3):
    obj = checkout / f"decomp41-{i}.o"
    subprocess.run([compilers[i], "-std=c++17", "-c", checkout / "decomp41.C", "-o", obj],
                   check=True, timeout=10)
    table = subprocess.check_output(["readelf", "-sW", obj], text=True, timeout=5)
    for symbol, binding in (("_ZDC1a1b1cE", "GLOBAL"), ("_ZDC1d1e1fE", "WEAK")):
        if not re.search(rf"OBJECT\s+{binding}\s+DEFAULT\s+\d+\s+{symbol}$", table, re.M):
            raise SystemExit(f"{labels[i]} incorrect binding for {symbol}: {table}")
    print(f"GCC decomp41.C {labels[i]} global and weak symbols OK")
# The compile-only cases need a separate entry point or definition.
conversion_driver = checkout / "invoke-conversion.cpp"
conversion_driver.write_text("void ao(); int main() { ao(); }\n")
variadic_driver = checkout / "empty-arguments.cpp"
variadic_driver.write_text("void g(...) {}\n")
driver = checkout / "invoke-constant.cpp"
driver.write_text("int foo(); int main() { return foo() != 1; }\n")
# Instantiate the function template even though the upstream compile-only
# test never calls it. Keep the original source intact.
compose_driver = checkout / "invoke-composition.cpp"
compose_driver.write_text('#include "constexpr-if27.C"\nint main(){auto f=compose([](auto x){return x*2;},'
                          '[](auto x){return x+1;}); return f(20)!=42 || compose()(42)!=42;}\n')
instantiate = checkout / "instantiate-unnamed.cpp"
instantiate.write_text('#include "constexpr-if33.C"\nint main() { d<int>(); }\n')
# A definition of the fallback overload makes the original compile-only
# case linkable. Choosing the other declaration must not link.
fallback = checkout / "instantiate-fallback.cpp"
fallback.write_text('#include "auto1.C"\ntemplate<class T> void g() {}\n')
# The upstream test declares the insertion template but does not define it.
# Keep its main and fold intact, and check both calls including the array.
insertion = checkout / "instantiate-insertion.cpp"
insertion.write_text('#define main fold_entry\n#include "fold8.C"\n#undef main\n'
                     'int calls; int observe(int n){return n==15?1:0;}\n'
                     'int observe(const char *p){return p[0]==10 && !p[1]?2:0;}\n'
                     'template<class T> Sink &operator<<(Sink &out,const T &x){'
                     'calls=calls*10+observe(x);return out;}\n'
                     'int main(){return fold_entry()!=0 || calls!=12;}\n')
mixed = checkout / "instantiate-mixed.cpp"
mixed.write_text('#include "fold10.C"\nint main(){bar();foo(seq<>{});return 0;}\n')
for name in runtime_cases + ["auto1.C", "fold1.C", "fold8.C", "fold10.C", "fold-lambda.C", "fold-lambda4.C", "constexpr-if25.C", "constexpr-if33.C"]:
    extra = {"constexpr-if20.C": [conversion_driver], "constexpr-if25.C": [driver], "constexpr-if35.C": [variadic_driver]}.get(name, [])
    source = {"constexpr-if27.C": compose_driver, "constexpr-if33.C": instantiate, "auto1.C": fallback, "fold8.C": insertion, "fold10.C": mixed}.get(name, checkout / name)
    print("GCC cpp1z runtime checking", name, flush=True)
    for i, compiler in enumerate(compilers):
        program = checkout / f"selection-{i}"
        support = [root / "libc/linux.cpp"] if i >= 2 and name == "eval-order2.C" else extra
        exercise(i, name, program, source, support)
    print("GCC cpp1z runtime OK", name)

# Keep the original main. Exercise both templates through baz before entry.
source = checkout / "execute-decomp28.cpp"
source.write_text((root / "tests/external/tuple-driver.cpp").read_text())
for i in range(len(compilers)):
    exercise(i, "decomp28.C", checkout / f"tuple-28-{i}", source)
print("GCC cpp1z decomposition runtime OK decomp28.C", flush=True)

# decomp17 binds a reference to a temporary and is syntax-only.
for name, body in [
        ("decomp13.C", "int main(){gg=20; N::M::nn=22; v=3; return std::vv+ff!=42 || c[0]!=20 || c[1]!=22 || a.i!=0 || v!=3;}"),
        ("decomp41.C", "int main(){a=19;d=23;return a+d!=42 || b || c || e || f;}"),
        ("decomp15.C", "int main(){foo();return 0;}"),
        ("decomp34.C", "int main(){t=10; A::B::u=12; A::B::v=20; return t+A::B::u+A::B::v+A::B::ww!=42;}"),
        ("decomp31.C", "int main(){return !(a && b && foo<S>());}"),
        ("decomp23.C", "int main(){std::tuple<int> t{42};return foo(t)!=42;}"),
        ("decomp29.C", "A f(){return A{42, 7, 9};}")]:
    source = checkout / f"execute-{name}"
    source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"tuple-{name}-{i}", source)
    print("GCC cpp1z decomposition runtime OK", name, flush=True)

# C++14 init-captures remain part of the C++17 language. Include the
# negative companion to the single-argument pack case in the same manifest.
capture_cases = ["lambda-init"] + [f"lambda-init{i}" for i in range(1, 21)] + ["lambda-init15a"]
capture_rows = survey("cpp1y", capture_cases, "captures.json")
capture_runtime = ["lambda-init8.C", "lambda-init10.C", "lambda-init.C", "lambda-init1.C", "lambda-init3.C", "lambda-init4.C", "lambda-init5.C", "lambda-init11.C", "lambda-init12.C", "lambda-init14.C", "lambda-init15.C", "lambda-init18.C"]
for row in capture_rows:
    name = row["name"]
    # The Ubuntu G++ and Clang releases can disagree on the declared
    # type of a non-mutable init-capture. Both TinyCPP generations must
    # still satisfy the unchanged GCC regression, including its aliases.
    if name == "lambda-init20.C":
        print("Init-capture decltype", row, flush=True)
        if row["accepted"][2:] != [True, True]:
            raise SystemExit(f"lost init-capture decltype coverage: {row}")
    # lambda-init13 only declares get(). The writer regression provides
    # a real referent and definition for the runtime write-back check.
    if (name in capture_runtime or name == "lambda-init13.C") and row["status"] != "accepted":
        raise SystemExit(f"lost init-capture coverage for {name}: {row['diagnostics']}")
    # Some G++ versions only warn about repeated captures. Check the
    # required diagnostic directly on both generations, even when -w
    # suppresses the reference warning.
    if name in {"lambda-init2.C", "lambda-init19.C"}:
        reason = "duplicate lambda capture" if name == "lambda-init19.C" else "redundant lambda capture"
        if row["accepted"][2:] != [False, False] or not all(reason in d for d in row["diagnostics"][2:]):
            raise SystemExit(f"missing capture diagnostic for {name}: {row}")
    if name in {"lambda-init6.C", "lambda-init7.C", "lambda-init9.C", "lambda-init15a.C", "lambda-init16.C"}:
        if row["status"] != "all-rejected":
            raise SystemExit(f"expected rejection of {name}: {row['diagnostics']}")
checkout = sources / "cpp1y"
observe = checkout / "observe-capture.cpp"
observe.write_text("void foo(); int calls; void bar(int i) { calls += i + 1; }\n"
                   "int main() { foo(); return calls != 2; }\n")
constructed = checkout / "constructed.cpp"
constructed.write_text('#include "lambda-init10.C"\nint main() { return sizeof(a) != 1; }\n')
for name in capture_runtime + ["lambda-init20.C"]:
    extra = [observe] if name == "lambda-init18.C" else []
    print("GCC cpp1y runtime checking", name, flush=True)
    for i, compiler in enumerate(compilers):
        if name == "lambda-init20.C" and not next(r for r in capture_rows if r["name"] == name)["accepted"][i]:
            print("Reference rejected during syntax survey", compiler, name, flush=True)
            if i >= 2:
                raise RuntimeError("TinyCPP must execute lambda-init20.C")
            exercise(i, name, None, checkout / name, skip=True)
            continue
        program = checkout / f"capture-{i}"
        source = constructed if name == "lambda-init10.C" else checkout / name
        exercise(i, name, program, source, extra)
    print("GCC cpp1y runtime OK", name)

def lambda_suite(suite, cases, report, drivers, invalid):
    checkout = sources / suite
    for row in survey(suite, cases, report):
        name = row["name"]
        # Clang suppresses its C++20 extension diagnostic under -w.
        # Keep the original survey result and verify strict mode separately.
        if name in {"lambda-this1.C", "lambda-this8.C"}:
            if row["accepted"][2:] != [False, False]:
                raise SystemExit(f"invalid this capture in C++17: {row}")
        elif name == "constexpr-lambda12.C":
            if row["accepted"][2:] != [False, False] or not all(
                    "variable requires an initializer" in text for text in row["diagnostics"][2:]):
                raise SystemExit(f"missing C++17 uninitialized-local diagnostic: {row}")
            for compiler in compilers[:2]:
                strict = subprocess.run([compiler, "-std=c++17", "-pedantic-errors", "-fsyntax-only", checkout / name],
                                        timeout=10, capture_output=True, text=True)
                if strict.returncode != 1 or "uninitialized" not in strict.stderr:
                    raise SystemExit(f"{compiler} strict constexpr check failed: {strict.stderr}")
            print("C++17 uninitialized lambda local rejected in strict mode by all four compilers", flush=True)
        elif name in invalid and row["status"] != "all-rejected":
            raise SystemExit(f"missing C++17 lambda diagnostic: {row}")
        if name not in drivers:
            continue
        if row["status"] != "accepted":
            raise SystemExit(f"lost lambda coverage: {row}")
        body = drivers[name]
        source = checkout / name
        if body:
            source = checkout / f"execute-{name}"
            source.write_text(f'#include "{name}"\nint main() {{ {body} }}\n')
        for i in range(len(compilers)):
            exercise(i, name, checkout / f"lambda-{i}", source)
        print("GCC lambda runtime OK", name, flush=True)


# Keep the original nested directory in both reports. lambda-conv.C's
# C++11-only assembly directive does not apply in the C++17 language mode.
conversion_cases = ["lambda-conv"] + [f"lambda-conv{i}" for i in range(2, 16)]
conversion_drivers = {
    "lambda-conv.C": None,
    "lambda-conv2.C": None,
    "lambda-conv4.C": "func();",
    "lambda-conv5.C": "test();",
    "lambda-conv6.C": None,
    "lambda-conv7.C": None,
    "lambda-conv9.C": "Object value; value.Method();",
    "lambda-conv13.C": None,
    "lambda-conv14.C": "foo();",
}
lambda_suite("cpp0x/lambda", conversion_cases, "lambda-conv.json", conversion_drivers,
             {"lambda-conv8.C", "lambda-conv11.C", "lambda-conv15.C"})

# Case 14 explicitly requires C++14. Case 25 is ill-formed with no
# diagnostic required, so it cannot provide a stable comparison.
constant_cases = [f"constexpr-lambda{i}" for i in range(1, 29) if i not in (14, 25)]
constant_drivers = {
    "constexpr-lambda1.C": "return x != 9 || Add5(37) != 42;",
    "constexpr-lambda2.C": "return AddEleven(31) != 42;",
    "constexpr-lambda3.C": "return add(19, 23)() != 42;",
    "constexpr-lambda4.C": "return I != 3 || ID(42) != 42;",
    "constexpr-lambda5.C": "return addOneFp(41) != 42 || addOne(41) != 42;",
    "constexpr-lambda9.C": "return [](int x){ [&x]{x+=2;}(); return x; }(40) != 42;",
    "constexpr-lambda11.C": "return bind(monad(42))(monad)() != 42;",
    "constexpr-lambda15.C": None,
    "constexpr-lambda16.C": None,
    "constexpr-lambda17.C": "ok_0(1); ok_1(2); fail_0(3);",
    "constexpr-lambda18.C": None,
    "constexpr-lambda19.C": None,
    "constexpr-lambda20.C": None,
    "constexpr-lambda21.C": "return A<0>::e != 0 || A<1>::E::e != 0;",
    "constexpr-lambda22.C": "return foo<int>() != 5 || foo<long>() != 5;",
    "constexpr-lambda23.C": None,
    "constexpr-lambda24.C": "return i != 42 || foo() != 42;",
    "constexpr-lambda26.C": "baz(A{});",
    "constexpr-lambda27.C": "return g.c != 1 || D::d['A'] != 1 || D::d['J'] != 0 || D{}.foo('J').c != 0;",
    "constexpr-lambda28.C": "test<true, true>(); return 0;",
}
lambda_suite("cpp1z", constant_cases, "constexpr-lambda.json", constant_drivers,
             {"constexpr-lambda8.C", "constexpr-lambda12.C", "constexpr-lambda13.C"})

receiver_cases = [f"lambda-this{i}" for i in range(1, 9)]
receiver_drivers = {
    "lambda-this2.C": None,
    "lambda-this3.C": "S s{}; return x != 5 || s.i != 5;",
    "lambda-this4.C": "S v{}; return v.i != 5 || v.a != 6 || s.i != v.i || s.a != v.a;",
    "lambda-this6.C": "return foo().a != 6;",
    "lambda-this7.C": "X x; x.foo();",
}
lambda_suite("cpp1z", receiver_cases, "lambda-this.json", receiver_drivers, set())

list_cases = ["constexpr-initlist"] + [f"constexpr-initlist{i}" for i in range(2, 12)] + ["constexpr-initlist11a"]
list_cases.append("initlist-eh1")
list_rows = survey("cpp0x", list_cases, "initlists.json")
for row in list_rows:
    if row["name"] in {"constexpr-initlist.C", "constexpr-initlist2.C", "constexpr-initlist3.C", "constexpr-initlist4.C", "constexpr-initlist5.C", "constexpr-initlist6.C", "constexpr-initlist8.C", "constexpr-initlist9.C", "constexpr-initlist10.C", "constexpr-initlist11.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost static list constant evaluation: {row}")
    if row["name"] == "constexpr-initlist7.C" and (row["status"] != "all-rejected" or
            not all("function parameter is not a constant initializer" in d for d in row["diagnostics"][2:])):
        raise SystemExit(f"missed nondependent constant initializer: {row}")
    if row["name"] == "constexpr-initlist11a.C" and row["accepted"][2:] != [False, False]:
        raise SystemExit(f"accepted an invalid local constexpr backing array: {row}")
driver = sources / "cpp0x" / "check-list.cpp"
for i in range(len(compilers)):
    exercise(i, "initlist-eh1.C", driver.with_name(f"list-unwind-{i}"), driver.with_name("initlist-eh1.C"))
print("GCC cpp0x runtime OK initlist-eh1.C")
for i in range(len(compilers)):
    exercise(i, "constexpr-initlist.C", driver.with_name(f"custom-list-{i}"), driver.with_name("constexpr-initlist.C"))
print("GCC cpp0x runtime OK constexpr-initlist.C")

driver.write_text('#include "constexpr-initlist2.C"\nint main(){int s=0; for(int i:list) s+=i; return s!=10;}\n')
for i, compiler in enumerate(compilers):
    program = driver.with_name(f"list-{i}")
    exercise(i, "constexpr-initlist2.C", program, driver)
print("GCC cpp0x runtime OK constexpr-initlist2.C")

for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-initlist3.C", driver.with_name(f"first-{i}"), driver.with_name("constexpr-initlist3.C"))
print("GCC cpp0x runtime OK constexpr-initlist3.C")

driver = sources / "cpp0x" / "base-list.cpp"
driver.write_text("""#include "constexpr-initlist4.C"
constexpr B b{};
constexpr B2 b2{};
static_assert(b.i == 0 && b2.i == 1);
struct Probe : D { int read() const { return i; } };
int main() { Probe p; return p.read() || b.i || b2.i != 1; }
""")
for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-initlist4.C", driver.with_name(f"base-list-{i}"), driver)
print("GCC cpp0x runtime OK constexpr-initlist4.C")

# This upstream compile-only fixture intentionally omits delete. Keep it
# unchanged and run leak checks on the paired allocations in allocation.cpp.
for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-initlist5.C", driver.with_name(f"allocate-{i}"), driver.with_name("constexpr-initlist5.C"))
print("GCC cpp0x runtime OK constexpr-initlist5.C")

driver = sources / "cpp0x" / "reset-list.cpp"
driver.write_text('#include "constexpr-initlist6.C"\n'
                  'int main(){ R r{}; r.p.p=42; r.q.q=1; foo(&r); return r.p.p!=0 || r.q.q!=127; }\n')
for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-initlist6.C", driver.with_name(f"reset-{i}"), driver)
print("GCC cpp0x runtime OK constexpr-initlist6.C")

for i in range(len(compilers)):
    exercise(i, "constexpr-initlist9.C", driver.with_name(f"grid-{i}"), driver.with_name("constexpr-initlist9.C"))
print("GCC cpp0x runtime OK constexpr-initlist9.C")

driver = sources / "cpp0x" / "ellipsis-list.cpp"
driver.write_text('#include "constexpr-initlist10.C"\n'
                  'static_assert(b == 0);\nint main(){ C v{}; return v.c[0] != 0; }\n')
for i, compiler in enumerate(compilers):
    exercise(i, "constexpr-initlist10.C", driver.with_name(f"ellipsis-list-{i}"), driver)
print("GCC cpp0x runtime OK constexpr-initlist10.C")

for i, compiler in enumerate(compilers):
    program = driver.with_name(f"static-list-{i}")
    exercise(i, "constexpr-initlist11.C", program, driver.with_name("constexpr-initlist11.C"))
print("GCC cpp0x runtime OK constexpr-initlist11.C")

# P0127 and subsequent bug reports. Keep the upstream files unchanged
# and instantiate the compile-only cases through separate drivers.
value_rows = survey("cpp1z", [f"nontype-auto{i}" for i in range(1, 25)], "nontype-auto.json")
value_drivers = {
    1: "R n = 42; return sizeof(n) != sizeof(long) || n != 42;",
    2: "V n = 42; return sizeof(n) != sizeof(sizeof 0) || n != 42;",
    5: "i = 42; t1 = &i; t2 = &p; *t2 = t1; return *p != 42;",
    7: "foo(); constexpr_string<42>(42L); return 0;",
    8: "meow<'a'> other; return sizeof(other) != sizeof(m);",
    10: "A<0>::B<42> b; return sizeof(b) != 1;",
    11: "Outer<0>::Inner<1> x; return sizeof(x) != 1;",
    12: "type v; val<0> *a = &v; val<0u> *b = &v; return !a || !b;",
    13: "return test() != 3 || X<func>::call(19,23) != 42;",
    14: None,
    15: "f0_call();",
    16: "test(); return 0;",
    18: "return a != 42 || g(K<21>{}) != 21;",
    19: "int n = 42; type r = n; r = 7; return n != 7;",
    22: None,
}
checkout = sources / "cpp1z"
for i, row in enumerate(value_rows, 1):
    if i in (3, 17) and row["status"] != "all-rejected":
        raise SystemExit(f"accepted invalid non-type argument: {row}")
    if (i in value_drivers or i in (4, 9, 20)) and row["status"] != "accepted":
        raise SystemExit(f"lost non-type value coverage: {row}")
    if i not in value_drivers:
        continue
    name = row["name"]
    if value_drivers[i] is None:
        for j in range(len(compilers)):
            exercise(j, name, checkout / f"value-{i}-{j}", checkout / name)
        print("GCC cpp1z runtime OK", name, flush=True)
        continue
    driver = checkout / f"exercise-value-{i}.cpp"
    definition = "template<class U, typename U::type N> int g(K<N>) { return N; }" if i == 18 else ""
    driver.write_text(f'#include "{name}"\n{definition}\nint main() {{ {value_drivers[i]} }}\n')
    for j, compiler in enumerate(compilers):
        program = checkout / f"value-{i}-{j}"
        exercise(j, name, program, driver)
    print("GCC cpp1z runtime OK", name, flush=True)

# The original main calls three declarations. Complete their definitions
# after the include so the deduced types and bounds are checked on replay.
driver = checkout / "exercise-bound.cpp"
driver.write_text("""#include "nontype-auto4.C"
template<class T, T n> void f(T, int (&)[n]) { static_assert(n == 42 && sizeof(T) == sizeof(int)); }
template<class T, T n> void g(int (&)[n], T) { static_assert(n == 42 && sizeof(T) == sizeof(int)); }
template<class T, T n> void h(int (&)[n]) { static_assert(n == 42 && sizeof(T) == sizeof(sizeof 0)); }
""")
for j, compiler in enumerate(compilers):
    program = checkout / f"bound-{j}"
    exercise(j, "nontype-auto4.C", program, driver)
print("GCC cpp1z runtime OK nontype-auto4.C", flush=True)

elision_rows = survey("cpp1z", [f"elide{i}" for i in range(1, 9)], "elision.json")
# elide3 declares a move constructor and a conversion to an rvalue
# reference without definitions. Exercise the same pattern in conversion-arguments.cpp.
if elision_rows[6]["status"] != "all-rejected" or not all(
        "deleted" in message for message in elision_rows[6]["diagnostics"][2:]):
    raise SystemExit(f"lost deleted conversion diagnostic: {elision_rows[6]}")
if elision_rows[2]["status"] != "accepted":
    raise SystemExit(f"lost reference conversion coverage: {elision_rows[2]}")
# Keep the regression sources intact. Supply observers for the four
# compile-only cases, including a constant instance with a noncopyable field.
constructed = checkout / "exercise-nested.cpp"
constructed.write_text('#include "elide6.C"\nconstexpr C original{};\n'
                       'int main() { C other; return &original.b.a == &other.b.a; }\n')
bases = checkout / "exercise-bases.cpp"
bases.write_text('#include "elide5.C"\nstatic_assert(__cpp_aggregate_bases >= 201603L);\n'
                 'int main() { return &c1 == &c2; }\n')
immovable = checkout / "exercise-immovable.cpp"
immovable.write_text("""#include "elide8.C"
int arrows, calls;
A instance;
A *B::operator->() { ++arrows; return &instance; }
immovable A::f() { ++calls; return {}; }
int main() {
    immovable first = f();
    if (calls != 2 || arrows) return 1;
    immovable second = g();
    return calls != 4 || arrows != 2;
}
""")
thrown = checkout / "exercise-throw-elision.cpp"
thrown.write_text("""#include "elide1.C"
int visits;
A::A() {}
void g(A) { ++visits; }
int main() {
    delete ap;
    b = true;
    int initial = visits;
    try { f(); }
    catch (const A &) { return visits != initial + 1; }
    return 1;
}
""")
for number, source in [(1, thrown), (2, checkout / "elide2.C"), (5, bases), (6, constructed), (8, immovable)]:
    row = elision_rows[number - 1]
    gcc_rejects = number == 8 and row["accepted"] == [False, True, True, True]
    if row["status"] != "accepted" and not gcc_rejects:
        raise SystemExit(f"lost copy elision coverage: {row}")
    for i, compiler in enumerate(compilers):
        exercise(i, row["name"], checkout / f"elide-{number}-{i}", source, skip=gcc_rejects and i == 0)
    print("GCC cpp1z runtime", row["name"], runtime["cpp1z/" + row["name"]], flush=True)

# Full consecutive virtual/override groups. Preserve unsupported multiple
# and virtual inheritance cases in the denominator, including compile-only tests.
override_cases = [f"override{i}" for i in range(1, 5)] + [
    "abstract-default1", "constexpr-virtual", "nsdmi-virtual1", "nsdmi-virtual1a", "nsdmi-virtual2"
] + [f"constexpr-virtual{i}" for i in range(2, 7)]
override_rows = survey("cpp0x", override_cases, "overrides.json")
for row in override_rows:
    if row["name"] in {"nsdmi-virtual1.C", "nsdmi-virtual1a.C"}:
        if row["status"] != "accepted":
            raise SystemExit(f"lost shared member initializer coverage: {row}")
        for i in range(len(compilers)):
            exercise(i, row["name"], sources / "cpp0x" / f"shared-{i}", sources / "cpp0x" / row["name"])
        print("GCC shared base initializer runtime OK", row["name"], flush=True)
    if row["name"] == "nsdmi-virtual2.C" and row["status"] != "accepted":
        raise SystemExit(f"lost virtual member initializer coverage: {row}")
    if row["name"] == "constexpr-virtual3.C":
        if row["status"] != "accepted":
            raise SystemExit(f"lost constant polymorphic layout coverage: {row}")
        # Both declaration orders must use the final dynamic type at runtime.
        source = sources / "cpp0x" / "constant-virtual-driver.cpp"
        source.write_text('#include "constexpr-virtual3.C"\n'
                          'int main(){ const A::Base2 *a=&A::der; const B::Base2 *b=&B::der;'
                          'return dynamic_cast<const A::Derived*>(a)!=&A::der || '
                          'dynamic_cast<const B::Derived*>(b)!=&B::der; }\n')
        for i in range(len(compilers)):
            exercise(i, row["name"], sources / "cpp0x" / f"constant-virtual-{i}", source)
        print("GCC constant virtual layout runtime OK", row["name"], flush=True)
    if row["name"] == "constexpr-virtual6.C":
        if row["status"] != "accepted":
            raise SystemExit(f"lost primary base layout coverage: {row}")
        for i in range(len(compilers)):
            exercise(i, row["name"], sources / "cpp0x" / f"primary-{i}", sources / "cpp0x" / row["name"])
        print("GCC primary base runtime OK", row["name"], flush=True)
    if row["name"] == "constexpr-virtual5.C":
        # With -w G++ may accept this C++20 extension even in C++17 mode.
        if any(row["accepted"][1:]) or not all("invalid virtual member specifier" in msg
                                                for msg in row["diagnostics"][2:]):
            raise SystemExit(f"invalid constexpr virtual declaration: {row}")
    if row["name"].startswith("override") or row["name"] == "abstract-default1.C":
        if row["status"] != "all-rejected":
            raise SystemExit(f"invalid virtual declaration: {row}")

virtual_cases = [f"virtual{i}" for i in range(1, 16)] + ["virtual15a", "override1"]
virtual_rows = survey("inherit", virtual_cases, "virtual.json")
checkout = sources / "inherit"
virtual_drivers = {
    "virtual5.C": None,
    "virtual6.C": "int seen; void A::B(){++seen;} B::B(){} int main(){C c; A &a=c; a.B(); return seen!=1;}",
    "virtual8.C": None,
    "virtual9.C": None,
    "virtual15a.C": None,
    "virtual11.C": "int main(){return foo(17,25)!=42;}",
    "virtual14.C": None,
    "virtual15.C": None,
}
for row in virtual_rows:
    name = row["name"]
    # The conversion and func in virtual4 have no definitions.
    if name == "virtual4.C" and row["status"] != "accepted":
        raise SystemExit(f"lost elaborated template argument: {row}")
    if name not in virtual_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost virtual dispatch coverage: {row}")
    source = checkout / name
    body = virtual_drivers[name]
    if body:
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        extra = [root / "libc/linux.cpp"] if i >= 2 and name == "virtual8.C" else ()
        exercise(i, name, checkout / f"dispatch-{name}-{i}", source, extra)
    print("GCC inherit virtual runtime OK", name, flush=True)

# thunk11 is a multi-file fixture outside this single-file set.
covariant_cases = [f"covariant{i}" for i in range(1, 24)] + [f"thunk{i}" for i in range(1, 11)]
covariant_rows = survey("inherit", covariant_cases, "covariant.json")
for row in covariant_rows:
    name = row["name"]
    # The original thunk10 leaks its allocation. qualified-types.cpp
    # exercises secondary-base dispatch with a stack object instead.
    if name == "thunk10.C" and row["status"] != "accepted":
        raise SystemExit(f"lost leading noinline attribute: {row}")
    if name in {"covariant12.C", "covariant14.C", "covariant23.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid covariant declaration: {row}")
    if name not in {"covariant2.C", "covariant3.C", "covariant4.C", "covariant5.C", "covariant6.C",
                    "covariant7.C", "covariant8.C", "covariant9.C", "covariant10.C", "covariant11.C",
                    "covariant13.C", "covariant17.C", "covariant18.C", "covariant21.C", "thunk7.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost covariant return coverage: {row}")
    source = checkout / name
    if name in {"covariant5.C", "covariant6.C", "covariant8.C", "covariant11.C"}:
        source = checkout / f"execute-{name}.cpp"
        driver = ("c18 obj; c11 *p=&obj; try { p->f8(); }" if name == "covariant11.C" else
                  "c3 obj; c1 *p=&obj; try { p->f2(); }")
        base = "" if name == "covariant11.C" else "c0 &c1::f2(){return *this;}"
        source.write_text(f'#include "{name}"\n{base}\nint main(){{{driver}'
                          'catch(int n){return n;} return 1;}\n')
    if name == "covariant7.C":
        source = checkout / "execute-covariant7.cpp"
        source.write_text('#include "covariant7.C"\n'
                          'c0 &c1::f2() volatile {throw 1;} c1 &c3::f2() volatile {throw 0;} '
                          'c1 &c6::f2() volatile {throw 2;} '
                          'int invoke(volatile c1 &obj){try{obj.f2();}catch(int n){return n;} return 3;} '
                          'int main(){c3 obj; return invoke(obj);}\n')
    if name == "covariant21.C":
        source = checkout / "execute-covariant21.cpp"
        source.write_text('#include "covariant21.C"\n'
                          'A::~A(){} B::~B(){} B *X::foo(int){throw 1;} '
                          'B *call(X &x){return x.foo(42);} '
                          'int main(){Y y; return call(y)!=nullptr || y.foo(1)!=nullptr;}\n')
    if name == "covariant10.C":
        source = checkout / "execute-covariant10.cpp"
        source.write_text('#include "covariant10.C"\n'
                          'c5 *test(c6 *p){return p->f33();}\n'
                          'int main(){c17 obj; return test(&obj)!=nullptr || obj.f33()!=nullptr;}\n')
    if name == "covariant13.C":
        source = checkout / "execute-covariant13.cpp"
        source.write_text('#include "covariant13.C"\nvoid B1::foo(){} I::~I(){} D::~D(){} '
                          'I &I::bar(){return *this;} B2 &call(B2 &b){return b.bar();} '
                          'int main(){D d; B2 *p=&d; return &call(*p)!=p;}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"covariant-{name}-{i}", source)
    print("GCC covariant runtime OK", name, flush=True)

# Include the whole dyncast range. no-rtti-voidptr.C intentionally leaks
# its allocation, so its source is surveyed without executing main.
cast_rows = survey("rtti", [f"dyncast{i}" for i in range(1, 8)] + ["no-rtti-voidptr"], "dynamic.json")
checkout = sources / "rtti"
for row in cast_rows:
    name = row["name"]
    if name == "dyncast6.C" and row["status"] != "all-rejected":
        raise SystemExit(f"invalid cast qualifiers: {row}")
    if name in {"dyncast2.C", "dyncast3.C", "dyncast4.C"}:
        if row["status"] != "accepted":
            raise SystemExit(f"lost reference or cross-cast coverage: {row}")
        for i in range(len(compilers)):
            exercise(i, name, checkout / f"cast-{name}-{i}", checkout / name)
        print("GCC reference or cross-cast runtime OK", name, flush=True)
        continue
    if name not in {"dyncast1.C", "dyncast5.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost pointer dynamic_cast coverage: {row}")
    source = checkout / f"execute-{name}"
    body = ("struct Probe : Junk { bool test(){ return AsBase() == this; } }; "
            "int main(){ Probe p; return !p.test(); }" if name == "dyncast1.C" else
            "int main(){ foo(); A *a=b; return dynamic_cast<B*>(a) != b; }")
    source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"cast-{name}-{i}", source)
    print("GCC pointer dynamic_cast runtime OK", name, flush=True)

# Use the real header and also test its omission. Leave fixtures defining
# a substitute std::type_info and the iostream-dependent case out of this set.
typeid_cases = [f"typeid{i}" for i in (1, 2, 3, 5, 7, 8, 9, 10, 11, 12)]
typeid_rows = survey("rtti", typeid_cases + ["typeid-complete1", "missing-typeinfo-include"], "typeid.json")
for row in typeid_rows:
    name = row["name"]
    if name in {"missing-typeinfo-include.C", "typeid3.C", "typeid8.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid typeid operand or missing header: {row}")
    if name not in {"typeid-complete1.C", "typeid2.C", "typeid5.C", "typeid10.C", "typeid11.C", "typeid12.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost typeid coverage: {row}")
    source = checkout / name
    if name == "typeid5.C":
        source = checkout / "invoke-typeid5.cpp"
        source.write_text('#include "typeid5.C"\nint main(){f();return typeid(S[])==typeid(S[3]);}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"identity-{name}-{i}", source)
    print("GCC typeid runtime OK", name, flush=True)

member_cases = [f"nsdmi{i}" for i in range(1, 18)] + [
    f"nsdmi-defer{i}" for i in range(1, 7)
] + ["nsdmi-sizeof", "nsdmi-const1", "nsdmi-array1", "nsdmi-array2", "nsdmi-aggr1"]
member_rows = survey("cpp0x", member_cases, "members.json")
checkout = sources / "cpp0x"
member_drivers = {
    "nsdmi1.C": None,
    "nsdmi-defer1.C": "int main(){ return a.i != 42 || a.j != 42; }",
    "nsdmi-defer2.C": "int main(){return a.i != 42;}",
    "nsdmi-defer4.C": None,
    "nsdmi-const1.C": "int main(){ g = 42; return s.v != 0 || S{}.v != 42; }",
    "nsdmi2.C": "int main(){ B x; return x.a1.i + x.a2.i + x.a3.i != 6; }",
    "nsdmi4.C": None,
    "nsdmi5.C": None,
    "nsdmi8.C": None,
    "nsdmi13.C": "int main(){ A x; if (x.p != &x) return 1; foo(); return 0; }",
    "nsdmi-defer3.C": "int main(){ return a1.t != 42; }",
    "nsdmi-array2.C": "int main(){ f(); auto v = StaticVector<3>::create(); return v._M_elems[2].value_ != 0; }",
    "nsdmi7.C": "int A::b = 20; int main(){ A x, y; x.c += 22; return y.c != 42 || &x.c != &A::b; }",
    "nsdmi-array1.C": "int count; s1::s1(){ ++count; } int main(){return count != 2;}",
    "nsdmi-aggr1.C": "int main(){ X x; return x.a.data[0] != 1 || x.a.data[1] != 2; }",
}
for row in member_rows:
    name = row["name"]
    if name in {"nsdmi-defer6.C", "nsdmi17.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"recursive member initializer accepted: {row}")
    if name == "nsdmi10.C" and (row["status"] != "all-rejected" or not all(
            "default member initializer required before end of enclosing class" in msg
            for msg in row["diagnostics"][2:])):
        raise SystemExit(f"premature nested default initialization: {row}")
    if name == "nsdmi3.C" and row["status"] != "all-rejected":
        raise SystemExit(f"explicit constructor used for copy initialization: {row}")
    if name not in member_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost default member initializer coverage: {row}")
    source = checkout / name
    if member_drivers[name]:
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{member_drivers[name]}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"members-{name}-{i}", source)
    print("GCC member runtime OK", name, flush=True)

union_cases = ["constexpr-union"] + [f"constexpr-union{i}" for i in range(2, 9)] + ["constexpr-union7a"]
union_rows = survey("cpp0x", union_cases, "unions.json")
checkout = sources / "cpp0x"
union_record = "static_assert(w.s.m==0 && !w.s.b); int main(){W x; return x.s.m || x.s.b || w.s.m || w.s.b;}"
union_drivers = {
    "constexpr-union7.C": union_record,
    "constexpr-union7a.C": union_record,
    "constexpr-union3.C": "static_assert(f.x==0); int main(){return f.x;}",
    "constexpr-union4.C": "int main(){return n.init_ || n.for_value_init;}",
    "constexpr-union6.C": ("static_assert(Test2::kConstant==10); "
                           "int main(){return &Test2::kConstant!=&Test1::kConstant || Test2::kConstant!=10;}"),
}
for row in union_rows:
    name = row["name"]
    if name in {"constexpr-union.C", "constexpr-union2.C", "constexpr-union8.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid constexpr union accepted: {row}")
    if name not in union_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost constexpr union coverage: {row}")
    source = checkout / f"invoke-{name}"
    body = union_drivers[name]
    source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"union-{name}-{i}", source)
    print("GCC constexpr union runtime OK", name, flush=True)

# Distinguish the C++17 direct-list rules from the older scoped-enum
# tests. The original P0138 file contains both valid and invalid statements.
enum_rows = survey("cpp1z", ["attributes-enum-1", "direct-enum-init1", "direct-enum-init2"],
                   "enum-init.json")
for row in enum_rows:
    if row["name"].startswith("direct-enum-init") and row["status"] != "all-rejected":
        raise SystemExit(f"expected rejection of invalid enum list: {row}")
    if row["name"] == "direct-enum-init2.C" and not all(
            "invalid or narrowing direct enum initializer" in msg for msg in row["diagnostics"][2:]):
        raise SystemExit(f"expected CWG 2374 identity diagnostic: {row}")
checkout = sources / "cpp0x"
enum_rows = survey("cpp0x", [f"enum{i}" for i in range(1, 16)], "scoped-enums.json")
enum_drivers = {
    "enum3.C": None,
    "enum5.C": ("int main(){return wrap<int>::val!=0 || dependant<identity<int>>::val!=0 "
                "|| sizeof(wrap<short>::E)!=2 || sizeof(dependant<identity<unsigned char>>::E)!=1;}"),
    "enum6.C": "int main(){return (E::e1 | E::e2) != E::e2 || (E{2} | E{1}) != E{3};}",
    "enum9.C": "E f(){return E{42};} int main(){return !b2;}",
    "enum10.C": None,
    # C++17 default ABI only. The original enum13 warning is for ABI v5.
    "enum12.C": None,
    "enum13.C": None,
    "enum14.C": "int main(){return !(E{3} & char(1)) || (E{2} & char(1));}",
}
for row in enum_rows:
    name = row["name"]
    if name in {"enum1.C", "enum2.C", "enum7.C", "enum15.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"invalid enum source accepted: {row}")
    if name not in enum_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost scoped enum coverage: {row}")
    source = checkout / name
    body = enum_drivers[name]
    if body:
        source = checkout / f"invoke-{name}"
        source.write_text(f'#include "{name}"\n{body}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"enum-{name}-{i}", source)
    print("GCC enum runtime OK", name, flush=True)

# Pairs of global and nested namespace declarations use the same
# unmodified upstream sources and both spellings of unscoped enumerators.
forward_rows = survey("cpp0x", [f"forw_enum{i}" for i in (1, 2, 3, 5, 6, 8, 10, 11, 12, 14, 15)],
                      "enum-forward.json")
for row in forward_rows:
    name = row["name"]
    if name == "forw_enum10.C":
        # Clang can accept conflicting dependent bases at instantiation.
        # G++ and both TinyCPP generations must continue to reject it.
        if row["accepted"] not in ([False, True, False, False], [False] * 4):
            raise SystemExit(f"unexpected dependent enum result: {row}")
    if name in {"forw_enum6.C", "forw_enum8.C", "forw_enum12.C", "forw_enum15.C"}:
        if row["status"] != "all-rejected":
            raise SystemExit(f"expected invalid enum declaration: {row}")
    if name in {"forw_enum8.C", "forw_enum10.C"} and not all(
            "inconsistent enum underlying type" in error for error in row["diagnostics"][2:]):
        raise SystemExit(f"missing instantiated enum conflict diagnostic: {row}")
    if name in {"forw_enum5.C", "forw_enum11.C", "forw_enum14.C"}:
        if row["status"] != "accepted":
            raise SystemExit(f"lost class enum definition: {row}")
        source = checkout / name
        if name == "forw_enum5.C":
            source = checkout / f"invoke-{name}"
            source.write_text(f'#include "{name}"\nint main(){{'
                              'return one::S::T::C1!=103 || two::S::T::C1!=103 || '
                              'int(one::S::T::E1::B1)!=102 || int(two::S::T::E1::A1)!=1;}\n')
        if name == "forw_enum11.C":
            source = checkout / f"invoke-{name}"
            source.write_text(f'#include "{name}"\nint main(){{T t{{}}; t.f(); '
                              'return t.A1!=1 || T::E2::A2!=23;}\n')
        for i in range(len(compilers)):
            exercise(i, name, checkout / f"member-{name}-{i}", source)
        print("GCC class enum runtime OK", name, flush=True)
        continue
    if name not in {"forw_enum1.C", "forw_enum2.C", "forw_enum3.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost forward declaration coverage: {row}")
    prefix = "" if name == "forw_enum1.C" else "S1::S2::"
    source = checkout / f"invoke-{name}"
    source.write_text(f'#include "{name}"\nint main(){{'
                      f'a1={prefix}E1::e12; b2={prefix}E2::e22; a3={prefix}E3::e32;'
                      f'b4={prefix}e42; a5={prefix}E5::e52;'
                      f'return a1==b1 || a2==b2 || a3==b3 || a4==b4 || a5==b5 || '
                      f'b4!=1 || a5!={prefix}e52 || sizeof(a5)!=2;}}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"forward-{name}-{i}", source)
    print("GCC forward enum runtime OK", name, flush=True)

# GCC 14.2 has no constexpr-array16.C. Test the numbered families as
# C++17 sources without applying dialect-specific DejaGNU warning options.
array_cases = ["constexpr-array"] + [f"constexpr-array{i}" for i in range(2, 29) if i != 16]
array_cases += ["constexpr-array-ptr"] + [f"constexpr-array-ptr{i}" for i in range(2, 11)]
array_cases += ["constexpr-ptrsub", "constexpr-ptrsub2"]
array_rows = survey("cpp0x", array_cases, "constexpr-arrays.json")
clang_array_bound = False
for row in array_rows:
    if row["name"] in {"constexpr-array5.C", "constexpr-array13.C", "constexpr-ptrsub2.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"expected rejection of an invalid array position: {row}")
    if row["name"] == "constexpr-array13.C" and any(
            "constexpr-array13.C:6:" not in msg or "global initializer must be a constant" not in msg
            for msg in row["diagnostics"][2:]):
        raise SystemExit(f"expected failure at the invalid dereference, after the pointer declaration: {row}")
    if row["name"] == "constexpr-array14.C" and row["accepted"] == [True, False, True, True]:
        # Clang can treat the in-class bound as unknown while instantiating
        # Holder<int>. Check the specific note before recording a difference.
        diagnosis = subprocess.run(["clang++", "-std=c++17", "-fsyntax-only", sources / "cpp0x" / row["name"]],
                                   timeout=10, capture_output=True, text=True)
        if diagnosis.returncode != 1 or "array without known bound" not in diagnosis.stderr:
            raise SystemExit(f"unexpected class array diagnostic: {diagnosis.stderr}")
        print("Clang reports unknown array bound during class instantiation", flush=True)
        clang_array_bound = True
    elif row["name"] in {"constexpr-array-ptr3.C", "constexpr-array-ptr8.C", "constexpr-array14.C", "constexpr-array17.C", "constexpr-array-ptr9.C", "constexpr-array27.C", "constexpr-array28.C"} and row["status"] != "accepted":
        raise SystemExit(f"lost array reference and callback coverage: {row}")
checkout = sources / "cpp0x"
name = "constexpr-array-ptr3.C"
driver = checkout / "exercise-constexpr-array-ptr3.cpp"
driver.write_text(f'#include "{name}"\nint main(){{int b[2]={{1,2}}; '
                  'if (!answer || !has_neg(a,is_negative) || has_neg(b,is_negative)) return 1; '
                  'b[0]=-1; return !has_neg(b,is_negative);}\n')
for i in range(len(compilers)):
    exercise(i, name, checkout / f"array-pointer-{i}", driver)
print("GCC constexpr array runtime OK", name, flush=True)
name = "constexpr-array14.C"
driver = checkout / "exercise-constexpr-array14.cpp"
driver.write_text(f'#include "{name}"\nstatic_assert(HI::F==1 && Holder<long>::array[1]==2);\n'
                  'int main(){const int *p=HI::array; return p!=Holder<int>::array || p[2]!=3;}\n')
for i in range(len(compilers)):
    exercise(i, name, checkout / f"array-member-{i}", driver, skip=i == 1 and clang_array_bound)
print("GCC constexpr array runtime OK", name, flush=True)

for name in ("constexpr-array2.C", "constexpr-array4.C", "constexpr-array8.C", "constexpr-array9.C",
             "constexpr-array15.C", "constexpr-array20.C", "constexpr-array22.C"):
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"main-{name}-{i}", checkout / name)
    print("GCC constexpr array runtime OK", name, flush=True)

for name, body in {
    "constexpr-array-ptr.C": "int data[]={11,22,42}; return var!=1 || get(data)!=42;",
    "constexpr-array-ptr2.C": "const int b[]={3,4}; return !answer || has_neg(b,IsNegative<int>{});",
    "constexpr-array-ptr5.C": "const int b[]={3,4}; return !answer1 || !answer2 || has_neg(b,is_negative);",
    "constexpr-array-ptr9.C": "a[1]=42; return test_eq(15) || !test_ne(15) || pa[14]!=a+2 || pa[11][-1]!=42;",
    "constexpr-array-ptr4.C": "const int b[]={1,2}; return !answer || has_neg(b,IsNegative{});",
    "constexpr-ptrsub.C": "return b!=&aa.x || b!=aa.begin() || *b!=0;",
    "constexpr-array21.C": "return s!=a[0] || t!=s || len(a[1])!=6 || len(a[2])!=9;",
    "constexpr-array7.C": "return table[0][0].a.i!=1 || table[0][0].a.j!=1;",
    "constexpr-array10.C": "return sa[0].i!=42 || sa[1].i!=42;",
    "constexpr-array19.C": "return test_string_member::b[1].a[1].a[2] || test_string_member::b[2].a[0].a[4];",
    "constexpr-array25.C": "Field f{40}; return f.fragments[0].off+f.fragments[1].off+f.fragments[2].off!=42;",
    "constexpr-array28.C": "for(int i=0;i<4;++i) if(!ds[i].cs[0].a.message || ds[i].cs[0].a.message[0]) return 1; return 0;",
    "constexpr-array27.C": """
        for (int r=0; r<42; ++r) for (int c=0; c<42; ++c)
            if (!h2.m[r][c].v || h2.m[r][c].p != &h2.m[r][c]) return 1;
        return h1.m[0][0].p != &h1.m[0][0];""",
    "constexpr-array26.C": "return !h1.m[0].v || !h2.m[41].v;",
    "constexpr-array24.C": "return a[0][0][0].a[0]!=0 || a[0][0][0].a[1]!=0;",
    "constexpr-array3.C": "foo(); C c(42); return c.c!=42;",
}.items():
    driver = checkout / f"exercise-{name}"
    driver.write_text(f'#include "{name}"\nint main(){{{body}}}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"array-{name}-{i}", driver)
    print("GCC constexpr array runtime OK", name, flush=True)

# Each e is a bool followed by an 8-byte self pointer at offset 8.
# Inspect the object before linking, independently of the execution driver.
def check_receiver_relocations(checkout, i):
    obj = checkout / f"receiver-{i}.o"
    subprocess.run([compilers[i], "-std=c++17", "-c", checkout / "constexpr-array27.C", "-o", obj],
                   timeout=10, check=True)
    relocations = subprocess.check_output(["readelf", "-rW", obj], text=True, timeout=10)
    offsets = {}
    for line in relocations.splitlines():
        fields = line.split()
        if len(fields) < 3 or fields[2] != "R_X86_64_64":
            continue
        if len(fields) != 7 or fields[5] != "+":
            raise SystemExit(f"unexpected receiver relocation: {line}")
        position, symbol_value, addend = (int(fields[j], 16) for j in (0, 3, 6))
        if position != symbol_value + addend + 8:
            raise SystemExit(f"incorrect receiver destination: {line}")
        offsets.setdefault(fields[4], []).append(addend)
    if sorted(sorted(v) for v in offsets.values()) != [[0], list(range(0, 42 * 42 * 16, 16))]:
        raise SystemExit(f"missing or duplicate receiver relocation in {obj}")
    print("GCC constexpr-array27.C", labels[i], "1765 receiver relocations OK", flush=True)


for i in (2, 3):
    check_receiver_relocations(checkout, i)

delegating = survey("cpp0x", ["constexpr-delegating", "constexpr-delegating2", "constexpr-delegating3"],
                    "delegating.json")
for row in delegating:
    name = row["name"]
    if row["status"] != "accepted":
        raise SystemExit(f"delegating constructor disagreement: {row}")
    body = ("S x{19}; return x.i != 19 || s.i != 42;" if name == "constexpr-delegating.C"
            else "return b1.b != b2.b || b1.b[0] != 10 || b2.b[2] != 30;" if name == "constexpr-delegating2.C"
            else "test x(7); return x.m != 0;")
    driver = checkout / f"exercise-{name}"
    driver.write_text(f'#include "{name}"\nint main(){{{body}}}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"delegating-{name}-{i}", driver)
    print("GCC delegating constructor runtime OK", name, flush=True)

addresses = survey("cpp0x", ["constexpr-nullptr", "constexpr-nullptr-1", "constexpr-nullptr-2",
                             "constexpr-object1", "constexpr-object2", "constexpr-ptrcomp1",
                             "constexpr-this1", "constexpr-67376"], "constant-addresses.json")
for row in addresses:
    name = row["name"]
    if name in {"constexpr-nullptr.C", "constexpr-nullptr-2.C", "constexpr-object1.C", "constexpr-object2.C", "constexpr-this1.C"}:
        if row["status"] != "all-rejected":
            raise SystemExit(f"expected invalid constant declaration: {row}")
    if name not in {"constexpr-67376.C", "constexpr-ptrcomp1.C", "constexpr-nullptr-1.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost static address comparison: {row}")
    body = ("return &i1==&i2 || i1+i2!=3;" if name == "constexpr-ptrcomp1.C"
            else "test_first_array_element(); test_first_null_array_element(); test_first_struct_member(); return 0;"
            if name == "constexpr-nullptr-1.C"
            else "const int *end=a.e+2; return end-a.e!=2 || end[-1]!=1;")
    driver = checkout / f"exercise-{name}"
    driver.write_text(f'#include "{name}"\nint main(){{{body}}}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"address-{name}-{i}", driver)
    print("GCC constant address runtime OK", name, flush=True)

utf8_cases = survey("cpp1z", ["utf8", "utf8-2", "utf8-neg"], "utf8.json")
for row in utf8_cases:
    # Some Clang versions report the older Unicode feature-test value.
    # Still require GCC and both generations to pass the upstream assertion.
    if (row["name"] == "utf8-2.C" and row["status"] == "reference-disagreement" and
            row["accepted"] == [True, False, True, True] and
            "Wrong value for __cpp_unicode_characters" in row["diagnostics"][1]):
        continue
    expected = "all-rejected" if row["name"] == "utf8-neg.C" else "accepted"
    if row["status"] != expected:
        raise SystemExit(f"UTF-8 literal regression: {row}")
driver = sources / "cpp1z" / "exercise-utf8.cpp"
driver.write_text('#include "utf8.C"\nint main(){return c!=u8c || x!=c || u8s[1]!=0;}\n')
for i, compiler in enumerate(compilers):
    exercise(i, "utf8.C", driver.with_name(f"utf8-{i}"), driver)
print("GCC UTF-8 runtime OK utf8.C")

literal_drivers = {
    "udlit-raw-op": "",
    "udlit-template": "",
    "udlit-tmpl-arg": """
template<char... C> int operator"" _abc(){return sizeof...(C);}
int main(){return 123_abc!=3 || operator"" _abc<'9'>()!=1;}
""",
    "udlit-tmpl-parms": """
template<char... C> Foo operator"" _Foo(){return Foo{};}
int main(){return sizeof(123_Foo)!=sizeof(Foo);}
""",
    "udlit-namespace-using-directive": "",
    "udlit-constexpr": "int main(){return sizeof(buffer)!=50*sizeof(double) || 21_grow!=42;}",
    "udlit-string-length": r'int main(){return "a\0b"_len!=3 || u"🙂"_len!=2 || U"🙂"_len!=1;}',
    "udlit-mangle": "int operator\"\" _w(const char *s){return s[0];}",
    "udlit-args2": """
int operator"" _a(const char *p){return p[1];}
int operator"" _b(const char *p){return p[2];}
int operator"" _a(const char *p, std::size_t n){return n+p[0];}
int operator"" _b(const char *p, std::size_t n){return n+p[1];}
int main(){return a!='2' || b!='3' || a2!='a'+3 || b2!='b'+3;}
""",
    "udlit-addr": """
bool operator"" _yn(const char *s, size_t n){return n==14 && s[6]==0 && s[13]=='!';}
int main(){return !tf || p("X",1);}
""",
}
literal_negative = ["udlit-tmpl-arg-neg", "udlit-tmpl-parms-neg", "udlit-clink-neg", "udlit-member-neg", "udlit-nonempty-str-neg",
                    "udlit-nosuffix-neg", "udlit-raw-op-string-neg", "udlit-namespace-ambiguous",
                    "udlit-nofunc-neg", "udlit-preproc-neg"]
for row in survey("cpp0x", list(literal_drivers) + literal_negative, "user-literals.json"):
    expected = "accepted" if row["name"][:-2] in literal_drivers else "all-rejected"
    if row["status"] != expected:
        raise SystemExit(f"literal operator regression: {row}")
for case, body in literal_drivers.items():
    driver = sources / "cpp0x" / f"exercise-{case}.cpp"
    driver.write_text(f'#include "{case}.C"\n{body}\n')
    for i in range(len(compilers)):
        support = [root / "libc/linux.cpp"] if i >= 2 and case == "udlit-raw-op" else ()
        exercise(i, case + ".C", driver.with_name(f"{case}-{i}"), driver, support)
    print("GCC literal runtime OK", case)

for row in survey("cpp0x", ["constexpr-specialization"], "specialization-errors.json"):
    if row["status"] != "all-rejected":
        raise SystemExit(f"specialization redeclaration regression: {row}")
for row in survey("cpp1z", ["constexpr-template1", "constexpr-template2"], "template-references.json"):
    if row["status"] != "accepted":
        raise SystemExit(f"static object template reference regression: {row}")
    name = row["name"]
    driver = sources / "cpp1z" / f"exercise-{name}.cpp"
    driver.write_text(f'#include "{name}"\nint main(){{g(); h();}}\n')
    for i in range(len(compilers)):
        exercise(i, name, driver.with_name(f"{name}-{i}"), driver)
    print("GCC static object reference runtime OK", name)

# Retain the complete numbered suite, including the cases that depend on
# exceptions, GNU extensions or library facilities outside our current subset.
null_cases = survey("cpp0x", [f"nullptr{i:02d}" for i in range(1, 47)], "nullptr.json")
# Compile-only upstream cases retain all original overload checks. Supply
# only the missing definitions and entry points in separate translation inputs.
null_drivers = {
    "nullptr01.C": "int main(){return cp1 || cp2 || cp3 || cp4;}",
    "nullptr02.C": "int main(){return np1!=np9 || np2!=np8 || np3!=np7 || np4!=np6 || np5!=nullptr;}",
    "nullptr05.C": "int main(){return pmf1!=nullptr || pmf2!=nullptr || pmf3!=nullptr || pmf4!=nullptr;}",
    "nullptr30.C": "int main(){return l1.head[0]!='m' || l1.tail.head!=123.4 || "
                   "l1.tail.tail.head.head!=1 || l1.tail.tail.head.tail!=2 || l1.tail.tail.tail.head!=nullptr;}",
    "nullptr29.C": "int main(){decltype(nullptr) n=nullptr;f(n);return n!=nullptr;}",
    "nullptr14.C": "char *f(char *p){return p;} int f(int n){return n;} long f(long n){return n;} int main(){test_f();}",
    "nullptr16.C": "template<class T> T h(T t){return t;} int main(){test_h();}",
    "nullptr18.C": "char *j(char *p){return p;} bool j(bool b){return b;} int main(){test_j();}",
    "nullptr39.C": "int main(){return foo();}",
    "nullptr40.C": "void A::bar(){} int main(){A a; a.bar(); return 0;}",
    "nullptr41.C": "void A::bar(){} int main(){A a; a.bar(); return 0;}",
    "nullptr44.C": "int main(){foo<(void*)0>(nullptr);foo<nullptr>();return 0;}",
}
for row in null_cases:
    name = row["name"]
    if name in {"nullptr03.C", "nullptr07.C", "nullptr10.C", "nullptr31.C",
                "nullptr36.C", "nullptr37.C", "nullptr46.C"} and row["status"] != "all-rejected":
        raise SystemExit(f"expected invalid null conversion or operation: {row}")
    if name not in null_drivers and name not in {"nullptr13.C", "nullptr20.C", "nullptr21.C", "nullptr23.C", "nullptr28.C", "nullptr32.C",
                    "nullptr33.C", "nullptr34.C", "nullptr35.C", "nullptr42.C", "nullptr45.C"}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost nullptr runtime case: {row}")
    source = sources / "cpp0x" / name
    if name in null_drivers:
        source = source.with_name(f"run-{name}.cpp")
        source.write_text(f'#include "{name}"\n{null_drivers[name]}\n')
    for i in range(len(compilers)):
        extra = [root / "libc/linux.cpp"] if i >= 2 and name == "nullptr20.C" else ()
        exercise(i, name, source.with_name(f"run-{name}-{i}"), source, extra)
    print("GCC nullptr runtime OK", name, flush=True)

# Survey the complete pinned PMF and constexpr-ptrmem families. The
# allocation-only fixture has no method definition and is never executed.
member_cases = ["alias-decl-pmf1", "constexpr-pmf1", "constexpr-pmf2", "constexpr-pmf3",
                "constexpr-ptrmem", "initlist-pmf1", "initlist-pmf2", "ptrmem-cst-arg1",
                "ptrmem-cst1"] + [f"constexpr-ptrmem{i}" for i in range(2, 7)]
member_rows = survey("cpp0x", member_cases, "member-pointers.json")
# This source intentionally dereferences address 1. Only check its type rules.
if next(row for row in member_rows if row["name"] == "constexpr-pmf1.C")["status"] != "accepted":
    raise SystemExit("lost namespace-qualified member pointer typedef")
checkout = sources / "cpp0x"
member_drivers = {
    "alias-decl-pmf1.C": "struct Handler{void out(int,int)const{}}; int main(){A<Handler> a; a.foo();}",
    "initlist-pmf1.C": None,
    "constexpr-ptrmem2.C": """int calls;
        void Outer::Bar(){++calls;}
        int main(){Outer obj; (obj.*Outer::foo.ptr)(); return calls != 1;}""",
    "constexpr-ptrmem4.C": "int main(){Foo obj; return (obj.*Foo::bar.h_)() != -1;}",
    "constexpr-ptrmem5.C": "int main(){foo();}",
    "constexpr-ptrmem6.C": "int main(){return !compare(&Foo::x) || compare(nullptr);}",
}
for row in member_rows:
    name = row["name"]
    if name not in member_drivers:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost member pointer runtime case: {row}")
    source = checkout / name
    entry = member_drivers[name]
    if entry:
        source = checkout / f"run-{name}.cpp"
        source.write_text(f'#include "{name}"\n{entry}\n')
    for i in range(len(compilers)):
        exercise(i, name, checkout / f"member-{name}-{i}", source)
    print("GCC member pointer runtime OK", name, flush=True)

# Conversion function templates. Preserve the complete upstream source,
# including negative tests and cases that are still unsupported.
conversion_numbers = [1, 2, 3, 4, 6, 9, 10, 11, 12, 13, 14, 19]
conversion_rows = survey("template", [f"conv{i}" for i in conversion_numbers],
                         "conversion-templates.json")
checkout = sources / "template"
for number, row in zip(conversion_numbers, conversion_rows):
    if number in {4, 11, 12, 13} and row["status"] != "all-rejected":
        raise SystemExit(f"expected invalid conversion template: {row}")
    if number not in {1, 2, 3, 6, 9, 10, 14, 19}:
        continue
    if row["status"] != "accepted":
        raise SystemExit(f"lost conversion template support: {row}")
    if number in {2, 3, 14, 19}:
        source = checkout / row["name"]
        if number == 14:
            source = checkout / "execute-conv14.C"
            source.write_text('#include "conv14.C"\nint main(){AutoCleanVariant x(nullptr,42);}\n')
        for i in range(len(compilers)):
            exercise(i, row["name"], checkout / f"conversion-{number}-{i}", source)
        print("GCC conversion template runtime OK", row["name"], flush=True)

# Select addresses by complete function type. Drivers only supply the
# definitions and entry points missing from the unchanged upstream files.
for suite, cases, drivers in [
        ("template", ["overload3", "overload5", "overload8", "overload10"], {
            "overload3.C": """
                int A::operator[](int i) const { return 42+i; }
                template<int N> A foo(){return A{};}
                A bar(A(*f)()){return f();}
                int main(){return baz<0>()!=42;}""",
            "overload5.C": """
                int foo::f(int n){return n+2;}
                int foo::g(int n){return n+1;}
                int main(){foo x; foo::fun p=foo::f;
                           return x.f() || p(40)!=42 || foo::f(40)!=42;}""",
            "overload8.C": """
                int main(){A a; int (A::*f)()=&A::foo<0>;
                           void (A::*g)()=&A::foo<0>; (a.*g)(); return (a.*f)();}""",
        }),
        ("overload", ["pmf2"], {
            "pmf2.C": """
                void B::foo(){}
                void B::foo(int){}
                template<class T> void B::bar(T){}
                template<class T> void B::bar(T,T){}""",
        })]:
    rows = survey(suite, cases, f"{suite}-addresses.json")
    checkout = sources / suite
    for row in rows:
        name = row["name"]
        intended = "all-rejected" if name == "overload10.C" else "accepted"
        if row["status"] != intended:
            raise SystemExit(f"unexpected function address result: {row}")
        if name not in drivers:
            continue
        source = checkout / f"execute-{name}"
        source.write_text(f'#include "{name}"\n{drivers[name]}\n')
        for i in range(len(compilers)):
            exercise(i, name, checkout / f"execute-{name}-{i}", source)
        print("GCC function address runtime OK", name, flush=True)

if len(syntax) != 852 or not runtime.keys() <= syntax.keys():
    raise SystemExit("incomplete GCC syntax matrix or untracked runtime file")
# A new success cannot compensate for losing an unrelated file. Check
# both TinyCPP builds even if the two reference compilers start disagreeing.
baseline = Path(__file__).with_name("gcc-required.txt").read_text().splitlines()
required = set(baseline)
if len(required) < 581 or len(required) != len(baseline) or not required <= syntax.keys():
    raise SystemExit(f"invalid GCC acceptance baseline, missing inputs {sorted(required - syntax.keys())}")
lost = sorted(required - tiny_accepted)
gained = sorted(name for name, category in syntax.items() if category == "accepted" and name not in required)
counts = dict(sorted(Counter(syntax.values()).items()))
print("GCC syntax total", len(syntax), counts)
(root / "build/comparison/gcc-summary.json").write_text(json.dumps(
    dict(revision=revision, commit=os.environ.get("GITHUB_SHA"), total=len(syntax),
         classifications=counts, files=syntax, required=len(required), lost=lost, gained=gained), indent=2) + "\n")
with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
    print(f"\n### GCC syntax total ({len(syntax)} distinct files)\n", file=summary)
    for category, count in counts.items():
        print(f"- {category} {count}", file=summary)

    print(f"- Required TinyCPP syntax cases {len(required)}, lost {len(lost)}, gained {len(gained)}", file=summary)
    for name in lost:
        print(f"- Regression `{name}`", file=summary)
print("GCC syntax baseline", len(required), "lost", lost, "gained", gained)
if lost:
    raise SystemExit(f"TinyCPP syntax regression in {', '.join(lost)}")

all_four = sum(all(r["status"] == "passed" for r in row.values()) for row in runtime.values())
totals = Counter(r["status"] for row in runtime.values() for r in row.values())
message = (f"GCC runtime: {len(runtime)} files, {all_four} passed on all four compilers, "
           f"{totals['passed']} successful runs, {totals['reference-rejected']} reference rejections, "
           f"{totals['reference-aborted']} reference assertion failures, "
           f"{totals['reference-const-copy']} reference const-copy selections")
print(message)
with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
    print(f"\n### GCC execution matrix\n\n{message}\n", file=summary)
    print("| Compiler | Passed | Syntax rejected | Assertion aborted | Const copy | Missing |", file=summary)
    print("|---|---:|---:|---:|---:|---:|", file=summary)
    by_compiler = {}
    differences = []
    for label in labels:
        outcomes = Counter()
        for case, row in sorted(runtime.items()):
            result = row.get(label, {})
            status = result.get("status", "missing")
            outcomes[status] += 1
            if status != "passed":
                differences.append(dict(file=case, compiler=label, status=status,
                                        syntax_exit=result.get("syntax_exit"), exit=result.get("exit")))
        by_compiler[label] = dict(outcomes)
        print(f"| {label} | {outcomes['passed']} | {outcomes['reference-rejected']} | "
              f"{outcomes['reference-aborted']} | {outcomes['reference-const-copy']} | "
              f"{outcomes['missing']} |", file=summary)
        print("GCC execution", label, by_compiler[label])
    for item in differences:
        code = item["syntax_exit"] if item["syntax_exit"] is not None else item["exit"]
        print(f"\n- {item['compiler']} `{item['file']}` {item['status']} ({code})", file=summary)
        print("GCC execution difference", item)
execution_report = dict(revision=revision, commit=os.environ.get("GITHUB_SHA"), files=len(runtime),
                        all_four=all_four, totals=dict(totals), compilers=by_compiler, differences=differences)
runtime_path.with_name("gcc-execution-summary.json").write_text(json.dumps(execution_report, indent=2) + "\n")
if len(runtime) < 413 or any(set(row) != set(labels) for row in runtime.values()):
    raise SystemExit("incomplete GCC runtime matrix")
for label in labels[2:]:
    if by_compiler[label] != {"passed": len(runtime)}:
        raise SystemExit(f"{label} failed to execute every GCC runtime case")
