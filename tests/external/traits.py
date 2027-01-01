"""CI-only C++17 trait checks for every cv layer of zero to two pointers."""
from itertools import product
import json
import os
from pathlib import Path
import subprocess
import tempfile

root = Path.cwd()
compilers = {
    "gcc": ["g++", "-pedantic-errors"],
    "clang": ["clang++", "-pedantic-errors"],
    "plain": [root / "build/plain/tcpp", "-I", root / "libcxx/include"],
    "standalone": [root / "build/standalone/tcpp2", "-I", root / "libcxx/include"],
}


def spelling(base, qualifiers):
    text = ("const " if qualifiers[0] else "") + base
    for qualified in qualifiers[1:]:
        text += " *const" if qualified else " *"
    return text


def categories(*, obj=True, array=False, void=False, signed=False, unsigned=False,
               null=False, pointer=False, enum=False, member=False):
    fundamental = signed or unsigned or void or null
    return dict(is_null_pointer=null, is_scalar=signed or unsigned or null or pointer or enum or member,
                is_fundamental=fundamental, is_compound=not fundamental,
                is_object=obj, is_array=array, is_void=void, is_signed=signed, is_unsigned=unsigned)


def destruction(valid=True, *, nothrow=True, trivial=True):
    return dict(is_destructible=valid, is_nothrow_destructible=valid and nothrow,
                is_trivially_destructible=valid and trivial)


def cases(base):
    for depth in range(3):
        for cv in product((False, True), repeat=depth + 1):
            unreferenced = spelling(base, cv)
            for ref in ("", " &", " &&"):
                original = unreferenced + ref
                scalar = not ref and not depth
                unsigned = base.startswith("unsigned") or base in ("bool", "char16_t", "char32_t")
                numeric = scalar and base not in ("Record", "Null")
                yield original, {
                    **categories(obj=not ref, signed=numeric and not unsigned, unsigned=numeric and unsigned,
                                 null=scalar and base == "Null", pointer=not ref and depth > 0),
                    "is_integral": numeric and base not in ("float", "double"),
                    "is_floating_point": scalar and base in ("float", "double"),
                    "is_arithmetic": numeric,
                    "is_function": False,
                    "is_const": not ref and cv[-1],
                    "is_pointer": not ref and depth > 0,
                    "is_reference": bool(ref),
                    "is_lvalue_reference": ref == " &",
                    "is_rvalue_reference": ref == " &&",
                    "remove_reference": unreferenced,
                    "remove_const": original if ref else spelling(base, (*cv[:-1], False)),
                    "remove_pointer": original if ref or not depth else spelling(base, cv[:-1]),
                }


def assertions(t, expected):
    for trait, result in expected.items():
        if isinstance(result, bool):
            yield f"static_assert(std::{trait}_v<{t}> == {str(result).lower()});"
        elif isinstance(result, int):
            dimension = "" if trait == "rank" else f", {trait[-1]}"
            query = "rank" if trait == "rank" else "extent"
            yield f"static_assert(std::{query}_v<{t}{dimension}> == {result});"
        else:
            yield f"static_assert(std::is_same_v<std::{trait}_t<{t}>, {result}>);"


records = []
with tempfile.TemporaryDirectory() as directory:
    src = Path(directory) / "traits.cpp"
    for base in ("bool", "char", "short", "int", "unsigned long long", "float", "double", "Record", "Null",
                 "wchar_t", "char16_t", "char32_t", "signed char", "unsigned char", "unsigned short",
                 "unsigned int", "long", "unsigned long", "long long"):
        lines = ["#include <type_traits>", "struct Record { int x; };", "using Null = decltype(nullptr);"]
        for t, expected in cases(base):
            records.append(dict(type=t, expected=expected))
            lines.extend(assertions(t, expected))
        src.write_text("\n".join(lines) + "\n")
        for name, cmd in compilers.items():
            print(f"Checking {base} on {name}", flush=True)
            subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Bounds, incomplete elements and void affect completeness without
    # changing the distinction between objects, references and pointers.
    lines = ["#include <type_traits>", "struct Forward;", "struct Record {};"]
    array_cases = [("int", [4]), ("const int", [2, 3]), ("int", [0]),
                   ("Record", [3]), ("const Record", [0, 2]), ("int *", [3])]
    for index, (element, dimensions) in enumerate(array_cases):
        bounds = [f"[{n}]" if n else "[]" for n in dimensions]
        base = element + "".join(bounds)
        alias = f"Array{index}"
        lines.append(f"using {alias} = {base};")
        for suffix in ("", " &", " &&", " *", " *const"):
            name = alias + suffix
            expected = categories(obj="&" not in suffix, array=not suffix, pointer="*" in suffix)
            shape = [] if suffix else dimensions
            expected.update(rank=len(shape), remove_extent=name if suffix else element + "".join(bounds[1:]),
                            remove_all_extents=name if suffix else element)
            for dim in range(3):
                expected[f"extent{dim}"] = shape[dim] if dim < len(shape) else 0
            records.append(dict(type=name, base=base, expected=expected))
            lines.extend(assertions(name, expected))
    for name in ("void", "const void", "void *", "const void *", "void *const", "const void *const",
                 "Forward", "const Forward", "Forward &", "Forward &&", "Forward *", "const Forward *"):
        void = name in ("void", "const void")
        expected = categories(obj=not void and "&" not in name, void=void, pointer="*" in name)
        records.append(dict(type=name, expected=expected))
        lines.extend(assertions(name, expected))
    src.write_text("\n".join(lines) + "\n")
    for name, cmd in compilers.items():
        print(f"Checking arrays, void and incomplete types on {name}", flush=True)
        subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Both scoped and unscoped enums remain distinct from their underlying
    # types, even before the definition introduces the enumerators.
    enum_cases = [(f"{key} Code : {base};", base) for key, base in product(("enum class", "enum"), (
        "bool", "signed char", "unsigned short", "int", "long", "unsigned long long",
        "wchar_t", "char16_t", "char32_t"))]
    enum_cases += [
        ("enum Code { a, b };", "unsigned int"),
        ("enum Code { a = -1, b = 42 };", "int"),
        ("enum Code { a = 2147483647, b };", "unsigned int"),
        ("enum Code { a = 4294967296UL };", "unsigned long"),
        ("enum Code { a = -1, b = 4294967296UL };", "long"),
        ("enum Code { a = 1ULL << 63 };", "unsigned long"),
    ]
    for declaration, base in enum_cases:
        lines = ["#include <type_traits>", declaration]
        for prefix, suffix in product(("", "const "), ("", " &", " &&", " *", " *const", " **")):
            t = prefix + "Code" + suffix
            expected = {**categories(obj="&" not in suffix, enum=not suffix, pointer="*" in suffix), "is_enum": not suffix, "is_integral": False, "is_arithmetic": False,
                        "is_class": False}
            if not suffix:
                expected["underlying_type"] = base
            records.append(dict(type=t, declaration=declaration, base=base, expected=expected))
            lines.extend(assertions(t, expected))
        src.write_text("\n".join(lines) + "\n")
        for name, cmd in compilers.items():
            print(f"Checking {declaration} on {name}", flush=True)
            subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # A fixed alias allows us to compare function types with their own
    # pointers and references, including the adjacent ellipsis spelling.
    for result, args, variadic, safe in product(
            ("void", "int"), ("", "int", "const long &", "int &&, double"), (False, True), (False, True)):
        parameters = args + ((", " if args else "") + "..." if variadic else "")
        signature = f"{result}({parameters})" + (" noexcept" if safe else "")
        lines = ["#include <type_traits>", f"using Fn = {signature};"]
        # Give every wrapper and function suffix a different discriminator.
        # Reconstruct R and A... as types, independently of the chosen tag.
        wrappers = {"": "", " *": "(*)", " *const": "(*const)", " &": "(&)", " &&": "(&&)"}
        lines += ["template<class...> struct Parts {};", "template<class> struct Split;"]
        for index, declarator in enumerate(wrappers.values()):
            for dots, no_throw in product((False, True), repeat=2):
                pattern = "R" + declarator + ("(A..., ...)" if dots else "(A...)")
                pattern += " noexcept" if no_throw else ""
                tag = index * 4 + dots * 2 + no_throw
                lines.append(f"template<class R, class... A> struct Split<{pattern}> {{ "
                             f"static constexpr int tag = {tag}; using result = R; "
                             "using params = Parts<A...>; };")
        for index, suffix in enumerate(wrappers):
            expected = {**categories(obj="*" in suffix, pointer="*" in suffix), "is_integral": False, "is_floating_point": False, "is_arithmetic": False,
                        "is_function": not suffix, "is_pointer": "*" in suffix,
                        "is_reference": "&" in suffix, "is_const": suffix.endswith("const"),
                        "remove_pointer": "Fn" if "*" in suffix else "Fn" + suffix}
            lines.extend(assertions("Fn" + suffix, expected))
            split = f"Split<Fn{suffix}>"
            tag = index * 4 + variadic * 2 + safe
            lines += [f"static_assert({split}::tag == {tag});",
                      f"static_assert(std::is_same_v<{split}::result, {result}>);",
                      f"static_assert(std::is_same_v<{split}::params, Parts<{args}>>);"]
            expected.update(signature_tag=tag, result=result, params=f"Parts<{args}>")
            records.append(dict(type="Fn" + suffix, signature=signature, expected=expected))
        src.write_text("\n".join(lines) + "\n")
        for cmd in compilers.values():
            subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    fields = ["int", "const int", "double", "Record", "int *", "int *const"]
    methods = ["int(int)" + cv + ref + spec
               for cv, ref, spec in product(("", " const"), (" &", " &&"), ("", " noexcept"))]
    for field in fields + methods:
        method = field in methods
        lines = ["#include <type_traits>", "struct Owner {};", "struct Record {};",
                 f"using Field = {field};", "using Member = Field Owner::*;"]
        for suffix in ("", " const", " &", " &&", " *", " *const"):
            member = "*" not in suffix and "&" not in suffix
            expected = {**categories(obj="&" not in suffix, member=member, pointer="*" in suffix), "is_integral": False, "is_floating_point": False, "is_arithmetic": False,
                        "is_member_pointer": member, "is_member_object_pointer": member and not method,
                        "is_member_function_pointer": member and method,
                        "is_pointer": "*" in suffix, "is_reference": "&" in suffix,
                        "is_const": suffix.endswith("const"), "is_function": False,
                        "is_trivial": "&" not in suffix}
            records.append(dict(type="Member" + suffix, field=field, expected=expected))
            lines.extend(assertions("Member" + suffix, expected))
        src.write_text("\n".join(lines) + "\n")
        for name, cmd in compilers.items():
            print(f"Checking {field} Owner::* on {name}", flush=True)
            subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Qualifiers on the pointer and the pointed-to object are independent.
    cv_names = ("", " const", " volatile", " const volatile")
    lines = ["#include <type_traits>"]
    for inner, outer, ref in product(cv_names, cv_names, ("", " &", " &&")):
        pointee = f"int{inner}"
        pointer = f"{pointee} *"
        full = pointer + outer + ref
        expected = dict(is_const=not ref and "const" in outer, is_volatile=not ref and "volatile" in outer,
                        is_pointer=not ref, remove_pointer=full if ref else pointee,
                        remove_const=full if ref else pointer + outer.replace(" const", ""),
                        remove_volatile=full if ref else pointer + outer.replace(" volatile", ""),
                        remove_cv=full if ref else pointer)
        records.append(dict(type=full, expected=expected))
        lines.extend(assertions(full, expected))
    src.write_text("\n".join(lines) + "\n")
    for name, cmd in compilers.items():
        print(f"Checking pointer cv transformations on {name}", flush=True)
        subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Vary the method qualifiers independently of the member pointer's
    # own const qualification. Distinguish an empty pack from a C ellipsis.
    for cv, ref, safe, variadic in product(cv_names, ("", " &", " &&"), (False, True), (False, True)):
        lines = ["#include <type_traits>", "struct Owner {};", "template<class...> struct Parts {};",
                 "template<class> struct Inspect;"]
        prefixes = ("", "short, long")
        for prefix, (tag, top) in product(prefixes, enumerate(cv_names)):
            pack = (prefix + ", " if prefix else "") + ("A..., ..." if variadic else "A...")
            if prefix:
                tag += len(cv_names)
            lines.append(f"template<class C, class R, class... A, bool B> "
                         f"struct Inspect<R(C::*{top})({pack}){cv}{ref} noexcept(B)> {{ "
                         "using owner = C; using result = R; using params = Parts<A...>; "
                         f"static constexpr bool safe = B; static constexpr int tag = {tag}; }};")
        tails = (("int", ""), ("long", "int, const long &"), ("int &", "int &&"))
        for k, (prefix, (result, args)) in enumerate(product(prefixes, tails)):
            parameters = ", ".join(s for s in (prefix, args, "..." if variadic else "") if s)
            # GCC 13 drops the ref qualifier when forming Fn Owner::* from
            # a function alias. Spell the target member pointer directly.
            signature = f"{result} (Owner::*)({parameters}){cv}{ref}" + (" noexcept" if safe else "")
            lines.append(f"using Method{k} = {signature};")
            for tag, top in enumerate(cv_names):
                member = f"Method{k}{top}"
                view = f"Inspect<{member}>"
                if prefix:
                    tag += len(cv_names)
                expected = dict(owner="Owner", result=result, params=f"Parts<{args}>", safe=safe, tag=tag)
                records.append(dict(type=member, signature=signature, expected=expected))
                for key in ("owner", "result", "params"):
                    lines.append(f"static_assert(std::is_same_v<{view}::{key}, {expected[key]}>);")
                lines += [f"static_assert({view}::safe == {str(safe).lower()});",
                          f"static_assert({view}::tag == {tag});"]
        src.write_text("\n".join(lines) + "\n")
        for name, cmd in compilers.items():
            print(f"Checking method decomposition {cv}{ref} {safe=} {variadic=} on {name}", flush=True)
            subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Concrete, abstract and final describe independent properties. A
    # pointer/reference wrapper must not inherit any of them from its target.
    first_class = len(records)
    lines = ["#include <type_traits>", "struct Empty {};", "struct Sealed final {};",
             "struct Dynamic { virtual int run() const {return 0;} };",
             "struct Interface { virtual int read() const = 0; };",
             "struct StillAbstract : Interface {};",
             "struct Reader final : Interface { int read() const override {return 1;} };",
             "struct Managed { virtual ~Managed() = default; };",
             "struct Shared : virtual Empty {};", "struct Second : virtual Empty {};",
             "struct Joined : Shared, Second {};", "struct AbstractShared : virtual Interface {};",
             "struct ManagedShared : virtual Managed {};",
             "struct Owner final : Managed {};", "union Variant { int i; double d; };"]
    for base in ("Empty", "Sealed", "Dynamic", "Interface", "StillAbstract", "Reader", "Managed", "Owner", "Variant",
                 "Shared", "Joined", "AbstractShared", "ManagedShared"):
        for prefix, suffix in product(("", "const "), ("", " &", " &&", " *", " *const", " **")):
            name = prefix + base + suffix
            plain = not suffix
            virtual_dtor = plain and base in ("Managed", "Owner", "ManagedShared")
            expected = {
                **categories(obj="&" not in suffix, pointer="*" in suffix),
                # Other virtual methods and virtual bases can coexist with a trivial destructor.
                **destruction(trivial=not virtual_dtor),
                "is_class": plain and base != "Variant",
                "is_union": plain and base == "Variant",
                "is_final": plain and base in ("Sealed", "Reader", "Owner"),
                "is_abstract": plain and base in ("Interface", "StillAbstract", "AbstractShared"),
                "is_polymorphic": plain and base not in ("Empty", "Sealed", "Variant", "Shared", "Joined"),
                "has_virtual_destructor": virtual_dtor,
            }
            records.append(dict(type=name, expected=expected))
            lines.extend(assertions(name, expected))
    src.write_text("\n".join(lines) + "\n")
    for name, cmd in compilers.items():
        print(f"Checking virtual class traits on {name}", flush=True)
        subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

    # Access is checked from an unrelated context. A derived destructor
    # can still call its protected base destructor. Only query Forward by reference.
    first_destruction = len(records)
    lines = ["#include <type_traits>", "struct Forward;", "using Fn = int(double) noexcept;",
             "using Bounded = int[2][3];", "using Unknown = int[];",
             "class Hidden { ~Hidden() = default; };", "using HiddenArray = Hidden[2];",
             "struct Protected { protected: ~Protected() = default; };",
             "struct Public : Protected {};", "struct Deleted { ~Deleted() = delete; };",
             "struct Risk { ~Risk() noexcept(false) {} };", "using RiskArray = Risk[2][3];",
             "struct Inherited : Risk {};", "struct Contained { Risk part; };",
             "struct Body { ~Body() {} Risk part; };",
             "struct Forced { ~Forced() noexcept {} Risk part; };", "struct Quiet { ~Quiet() {} };"]
    for types, expected in [
            (("void", "const void", "Fn", "Unknown", "Hidden", "Protected", "Deleted", "HiddenArray"),
             destruction(False)),
            (("int", "const int", "int *", "Fn *", "Fn &", "Fn &&", "Bounded", "Unknown &", "Public",
              "Hidden &", "Protected &&", "Deleted &", "Risk &", "Risk &&", "Risk *", "Forward &"),
             destruction()),
            (("Risk", "const Risk", "Inherited", "Contained", "Body", "RiskArray"),
             destruction(nothrow=False, trivial=False)),
            (("Forced", "Quiet"), destruction(trivial=False))]:
        for t in types:
            records.append(dict(type=t, expected=expected))
            lines.extend(assertions(t, expected))
    src.write_text("\n".join(lines) + "\n")
    for name, cmd in compilers.items():
        print(f"Checking destructor access and exception specifications on {name}", flush=True)
        subprocess.run([*cmd, "-std=c++17", "-fsyntax-only", src], check=True, timeout=30)

count = sum(len(record["expected"]) for record in records)
class_rows = records[first_class:first_destruction]
if len(class_rows) != 156 or any(len(row["expected"]) != 18 for row in class_rows):
    raise RuntimeError(f"incomplete class matrix: {len(class_rows)} rows, expected 156 x 18")
destruction_rows = records[first_destruction:]
if len(destruction_rows) != 32 or any(len(row["expected"]) != 3 for row in destruction_rows):
    raise RuntimeError(f"incomplete destructor matrix: {len(destruction_rows)} rows, expected 32 x 3")
if len(records) != 2760 or count != 34988:
    raise RuntimeError(f"incomplete trait matrix: got {len(records)} types and {count} assertions, "
                       "expected 2760 types and 34988 assertions")
out = root / "build/comparison/traits.json"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(json.dumps(dict(compilers=list(compilers), assertions=count, cases=records), indent=2) + "\n")
message = f"C++17 traits: {len(records)} types, {count} assertions per compiler, four compilers OK"
print(message)
with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
    print(f"\n### Type traits\n\n{message}", file=summary)
