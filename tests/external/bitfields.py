"""CI-only SysV x86-64 bit-field layout checks against independent integer masks."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

root = Path.cwd()
compilers = {
    "g++": ["g++", "-pedantic-errors"],
    "clang++": ["clang++", "-pedantic-errors"],
    "plain": [root / "build/plain/tcpp"],
    "standalone": [root / "build/standalone/tcpp2"],
}
cases = []
# Each object has exactly 64 named bits, so reading its representation
# cannot turn an unspecified padding byte into a test expectation.
for start in range(64):
    for width in range(1, 65 - start):
        for signed in (False, True):
            cases.append((start, width, signed))


def example(index, start, width, signed):
    suffix = 64 - start - width
    pattern = 0xd692_4b8c_35e7_a159
    low = pattern & ((1 << start) - 1)
    high = pattern >> (start + width)
    mask = (1 << width) - 1
    # Keep signed writes and increments representable, including width 1.
    before = (0x9c3a_55f0_3682_d719 & mask) | (1 << (width - 1))
    if signed:
        before -= 1 << width
    after = before + 1 if signed else (before + 1) & mask

    def raw(value):
        return low | ((value & mask) << start) | (high << (start + width))

    def literal(value):
        return str(value) + ("L" if signed else "UL")

    members = [f"unsigned long low : {start};"] if start else []
    members.append(f"{'long' if signed else 'unsigned long'} data : {width};")
    if suffix:
        members.append(f"unsigned long high : {suffix};")
    values = ([f"{low}UL"] if start else []) + [literal(before)] + ([f"{high}UL"] if suffix else [])
    return f"""
struct Row{index} {{ {' '.join(members)} }};
static_assert(sizeof(Row{index}) == 8 && alignof(Row{index}) == 8);
int check{index}() {{
    Row{index} row{{{', '.join(values)}}};
    if (bits(reinterpret_cast<const unsigned char *>(&row)) != {raw(before)}UL) return 1;
    if (row.data++ != {literal(before)}) return 2;
    if (row.data != {literal(after)}) return 3;
    if (bits(reinterpret_cast<const unsigned char *>(&row)) != {raw(after)}UL) return 4;
    return 0;
}}
"""


header = """
unsigned long bits(const unsigned char *p) {
    unsigned long result = 0;
    for (int i = 0; i < 8; ++i)
        result |= static_cast<unsigned long>(p[i]) << (8 * i);
    return result;
}
"""
# The process exit byte identifies up to 60 cases using four
# distinct failure codes per row. Compile each group as an independent TU.
group_size = 60
counts = dict.fromkeys(compilers, 0)
report = root / "build/comparison/bitfields.json"
report.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    source = work / "fields.cpp"
    for base in range(0, len(cases), group_size):
        group = cases[base:base + group_size]
        functions = [example(i, *case) for i, case in enumerate(group)]
        calls = [f"if ((status = check{i}())) return {4 * i} + status;" for i in range(len(group))]
        source.write_text(header + "".join(functions) + "int main(){int status;\n" +
                          "\n".join(calls) + "\nreturn 0;}\n")
        for label, command in compilers.items():
            exe = work / label
            subprocess.run([*command, "-std=c++17", source, "-o", exe], check=True, timeout=30)
            status = subprocess.run([exe], timeout=5).returncode
            if status:
                if 1 <= status <= len(group) * 4:
                    i, check = divmod(status - 1, 4)
                    print(example(i, *group[i]), flush=True)
                    raise SystemExit(f"{label} failed {group[i]} check {check + 1}")
                raise SystemExit(f"{label} group {base} unexpected status {status}")
            counts[label] += len(group)
        if base % 600 == 0:
            print("Bit-field layouts per compiler", base + len(group), flush=True)
if len(cases) != 4160 or any(n != len(cases) for n in counts.values()):
    raise SystemExit("incomplete bit-field coverage")
report.write_text(json.dumps(dict(commit=os.environ.get("GITHUB_SHA"), counts=counts,
                                  checks_per_layout=4, columns=["start", "width", "signed"],
                                  layouts=cases)) + "\n")
message = "SysV bit-fields: 4160 layouts, 16640 checks per compiler, four compilers OK"
print(message)
with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
    print(f"\n### Bit-field layout\n\n{message}", file=summary)
