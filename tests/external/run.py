"""CI-only differential tests. Never run upstream drivers or edit the fixtures."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
import os
import subprocess
import tempfile
import time
import urllib.request

ROOT = Path.cwd()
BUILD = ROOT / "build"
OUT = BUILD / "comparison"
OUT.mkdir(exist_ok=True)
SANDLER = BUILD / "writing-tests" / "tests"
GCC = "04696df09633baf97cdbbdd6e9929b9d472161d3"
CASES = ["expr/compound-asn1.C", "expr/comma1.C", "torture/pr34235.C",
         "torture/pr40335.C", "torture/pr56837.C", "torture/pushpop_macro.C"]
COMPILERS = [BUILD / "plain/tcpp", BUILD / "standalone/tcpp2"]


def fixtures():
    for chapter in range(1, 10):
        folder = SANDLER / f"chapter_{chapter}"
        files = sorted(folder.rglob("*.c"))
        if not files:
            raise RuntimeError(f"missing chapter {chapter}")
        for src in files:
            if src.stem.endswith("_client") and src.with_name(src.stem[:-7] + ".c").exists():
                continue
            client = src.with_name(src.stem + "_client.c")
            yield str(src.relative_to(SANDLER)), [src, client] if client.exists() else [src]
    for name in CASES:
        target = BUILD / "gcc-cases" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        url = f"https://raw.githubusercontent.com/gcc-mirror/gcc/{GCC}/gcc/testsuite/g++.dg/{name}"
        for attempt in range(3):
            try:
                with urllib.request.urlopen(url, timeout=15) as response:
                    data = response.read()
                if b"dg-do run" not in data or b"main" not in data:
                    raise ValueError(f"unexpected GCC fixture {name}")
                target.write_bytes(data)
                break
            except OSError:
                if attempt == 2:
                    raise
                time.sleep(2)
        yield "gcc/" + name, [target]


def run(args, cwd):
    p = subprocess.run(args, cwd=cwd, timeout=10, capture_output=True,
                       stdin=subprocess.DEVNULL, env={"PATH": "/usr/bin:/bin", "LC_ALL": "C"})
    if p.returncode < 0:
        raise RuntimeError(f"{args[0]} terminated by signal {-p.returncode}")
    return p


def execute(path, cwd):
    p = run([path], cwd)
    return [p.returncode, p.stdout.hex(), p.stderr.hex()]


def diagnostic(p):
    return p.stderr.decode(errors="replace").splitlines()[0][:400] if p.stderr else "no diagnostic"


def compare(name, sources, cwd):
    negative = "/invalid" in name
    gcc = name.startswith("gcc/")
    extra = []
    if not negative and (name.endswith("/stack_alignment.c") or
                         any(b"putchar(" in src.read_bytes() for src in sources)):
        flags = []
        if name.endswith("/stack_alignment.c"):
            flags.append("-DCHECK_STACK")
            extra.append(sources[0].with_name("stack_alignment_check_linux.s"))
        adapter = cwd / "abi.o"
        p = run(["cc", "-c", ROOT / "tests/external/abi.S", *flags, "-o", adapter], cwd)
        if p.returncode:
            raise RuntimeError(diagnostic(p))
        extra.append(adapter)
    oracle = []
    for host in ("g++", "clang++"):
        args = [host, "-x", "c++", "-std=c++17", "-pedantic-errors", "-fwrapv", "-Werror=return-type"]
        args += ["-fsyntax-only"] if negative else ["-o", "reference"]
        p = run(args + sources + (["-x", "none", *extra] if extra else []), cwd)
        if p.returncode not in (0, 1) or b"undefined reference" in p.stderr:
            raise RuntimeError(diagnostic(p))
        oracle.append(None if p.returncode else True if negative else execute("./reference", cwd))
    if oracle[0] != oracle[1]:
        return "reference-disagreement", repr(oracle)
    if negative and oracle[0] is not None:
        return "reference-accept", "valid in both C++ frontends"
    if not negative and oracle[0] is None:
        return "reference-reject", diagnostic(p)
    if gcc and oracle[0][0] != 0:
        raise RuntimeError(f"GCC dg-do run expected zero, got {oracle}")
    results = []
    for index, compiler in enumerate(COMPILERS):
        objects = []
        for part, src in enumerate(sources):
            obj = cwd / f"{index}-{part}.o"
            args = [compiler, "-c", src, "-o", obj]
            if gcc:
                args.append("-D__SIZE_TYPE__=unsigned long")
            p = run(args, cwd)
            if p.returncode:
                if p.returncode != 1 or obj.exists() or b"[ERROR]" not in p.stderr:
                    raise RuntimeError(f"not a clean rejection: {diagnostic(p)}")
                results.append(("negative" if negative else "unsupported", diagnostic(p)))
                break
            if not obj.is_file():
                raise RuntimeError("successful compile without object")
            if index and obj.read_bytes() != (cwd / f"0-{part}.o").read_bytes():
                raise RuntimeError("standalone and ordinary object bytes differ")
            objects.append(obj)
        else:
            if negative:
                results.append(("accepted-invalid", "both references diagnosed the input"))
                continue
            # Only fixtures with system calls or an external ABI checker use host linking.
            p = run(["cc" if gcc or extra else compiler, *objects, *extra, "-o", "program"], cwd)
            if p.returncode:
                results.append(("link-error", diagnostic(p)))
                continue
            actual = execute("./program", cwd)
            results.append(("positive", str(actual[0])) if actual == oracle[0] else
                           ("wrong-result", f"expected {oracle[0]}, got {actual}"))
    if results[0][0] != results[1][0]:
        raise RuntimeError(f"compiler disagreement: {results}")
    return results[0]


def check(item):
    name, sources = item
    with tempfile.TemporaryDirectory() as directory:
        try:
            status, detail = compare(name, sources, Path(directory))
        except (RuntimeError, subprocess.TimeoutExpired, OSError) as error:
            status, detail = "error", str(error)
    return dict(name=name, status=status, detail=detail)


items = list(fixtures())
with ThreadPoolExecutor(max_workers=3) as workers:
    rows = list(workers.map(check, items))
counts = Counter(row["status"] for row in rows)
print("TOTAL", len(rows), dict(counts))
for row in rows:
    if row["status"] not in ("positive", "negative"):
        print(row["status"], row["name"], row["detail"])
(OUT / "results.json").write_text(json.dumps(rows, indent=2) + "\n")
with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
    print("### C++17 differential tests\n\n| Result | Cases |\n|---|---:|", file=summary)
    for status, count in sorted(counts.items()):
        print(f"| {status} | {count} |", file=summary)
    print(f"| Total | {len(rows)} |", file=summary)
if set(counts) - {"positive", "negative", "reference-reject", "reference-accept"}:
    raise SystemExit("Review external test differences in results.json")
