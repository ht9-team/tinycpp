"""CI-only bit comparisons against both reference compilers, including decimal ties."""
from decimal import Decimal, localcontext
import json
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile

root = Path.cwd()
rng = random.Random(170046)
compilers = {"gcc": "g++", "clang": "clang++", "plain": root / "build/plain/tcpp",
             "standalone": root / "build/standalone/tcpp2"}
out = root / "build/comparison/floating.json"


def run(*cmd):
    return subprocess.run(cmd, check=True, timeout=30, stdout=subprocess.PIPE).stdout


def fixtures(width):
    fmt = "<f" if width == 32 else "<d"
    size = width // 8
    suffix = "f" if width == 32 else ""
    maximum = 0x7f7fffff if width == 32 else 0x7fefffffffffffff
    normal = 1 << (23 if width == 32 else 52)

    def decode(n):
        return struct.unpack(fmt, n.to_bytes(size, "little"))[0]

    cases = []
    def add(text, raw):
        cases.append((text + suffix, raw.to_bytes(size, "little")))

    # Two spellings of each exact target value, including both signs of zero.
    for n in [0, 1, 2, normal - 1, normal, normal + 1, maximum - 1, maximum] + [
            rng.randrange(maximum + 1) for _ in range(256)]:
        for sign in (0, 1):
            bits = n | (sign << (width - 1))
            value = decode(bits)
            add(repr(value), bits)
            add(value.hex(), bits)
    # Decimal values immediately below, at, and above an exact binary midpoint.
    # The expected target is derived from adjacent bit patterns, without parsing
    # the decimal via a host double. Include both even and odd low significands.
    with localcontext() as ctx:
        ctx.prec = 1300
        for n in [1, 2, normal - 1, normal, maximum - 1] + [
                rng.randrange(1, maximum) for _ in range(59)]:
            lo, hi = Decimal.from_float(decode(n)), Decimal.from_float(decode(n + 1))
            mid = (lo + hi) / 2
            step = (hi - lo) / 100000000000000000000
            for value, expected in [(mid - step, n), (mid, n + (n & 1)), (mid + step, n + 1)]:
                add(format(value, "e"), expected)
    return cases


def check(folder, width):
    kind, size = ("float", 4) if width == 32 else ("double", 8)
    cases = fixtures(width)
    expected = b"".join(raw for _, raw in cases)
    src = folder / f"binary{width}.cpp"
    count = 128
    # Keep operands finite, nonzero and well inside the normal range.
    def operand():
        return (rng.randrange(1, 1 << 20) * rng.choice([-1, 1]) / 4096).hex() + ("f" if width == 32 else "")
    numbers = ",\n".join(text for text, _ in cases)
    operands = ",\n".join(operand() for _ in range(2 * count))
    src.write_text(f'''extern "C" void dump(const void *, unsigned);
{kind} literals[{len(cases)}] = {{
{numbers}
}};
{kind} inputs[{count * 2}] = {{
{operands}
}};
int main() {{
    dump(literals, sizeof(literals));
    for (int i = 0; i < {count}; ++i) {{
        {kind} a = inputs[2 * i], b = inputs[2 * i + 1];
        {kind} results[4] = {{a + b, a - b, a * b, a / b}};
        dump(results, sizeof(results));
    }}
    return 0;
}}
''')
    reference = None
    for name, compiler in compilers.items():
        obj = folder / (name + ".o")
        exe = folder / name
        run(compiler, "-std=c++17", "-c", src, "-o", obj)
        run("g++", obj, folder / "dump.o", "-o", exe)
        data = run(exe)
        if len(data) != len(expected) + count * 4 * size:
            raise RuntimeError(f"{name} binary{width}: unexpected output length {len(data)}")
        if data[:len(expected)] != expected:
            for i, (literal, raw) in enumerate(cases):
                actual = data[i * size:(i + 1) * size]
                if raw != actual:
                    raise RuntimeError(f"{name} binary{width} case {i}: {literal} expected {raw.hex()} got {actual.hex()}")
        arithmetic = data[len(expected):]
        if reference is None:
            reference = arithmetic
        elif reference != arithmetic:
            first = next(i for i, (a, b) in enumerate(zip(reference, arithmetic)) if a != b) // size
            raise RuntimeError(f"{name} binary{width}: input pair {first // 4}, operator {'+-*/'[first % 4]}")
    print(f"binary{width}: {len(cases)} literal encodings, {count * 4} arithmetic results, four compilers OK")
    return dict(width=width, literals=len(cases), arithmetic=count * 4, compilers=list(compilers))


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    driver = folder / "dump.cpp"
    driver.write_text('#include <cstdio>\nextern "C" void dump(const void *p, unsigned n) { std::fwrite(p, 1, n, stdout); }\n')
    run("g++", "-c", driver, "-o", folder / "dump.o")
    results = [check(folder, width) for width in (32, 64)]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(seed=170046, results=results), indent=2) + "\n")
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
        print("\n### Floating-point bit comparisons\n", file=summary)
        for result in results:
            print(f"- binary{result['width']} passed {result['literals']} literals and {result['arithmetic']} runtime results on four compilers.", file=summary)
