#!/usr/bin/env python3
"""The layer check: includes, standard headers, outside functions,
math, instructions and hidden state. Prints one line per violation and exits 1 if any."""

import argparse
import json
import pathlib
import re
import subprocess
import sys

NM = "llvm-nm-21"
READELF = "llvm-readelf-21"
OBJDUMP = "llvm-objdump-21"
# Instructions that reach the outside world without a call. "int" counts only as int $0x80.
INSTRUCTIONS = {"rdtsc", "rdtscp", "rdrand", "rdseed", "rdpid", "rdpmc", "cpuid", "syscall", "sysenter"}
# The C math library. Any of these that layers.txt doesn't allow is banned.
LIBM = set("""acos asin atan atan2 cos sin tan acosh asinh atanh cosh sinh tanh exp exp2 expm1 log
log10 log1p log2 logb ilogb pow cbrt hypot erf erfc tgamma lgamma sqrt fabs floor ceil trunc round
lround llround rint lrint llrint nearbyint fma fmin fmax fdim copysign frexp ldexp scalbn scalbln
modf fmod remainder remquo nextafter nexttoward nan sincos exp10 pow10 j0 j1 jn y0 y1 yn""".split())
ROLE_SUFFIXES = [("_sim_test.cpp", "sim"), ("_real_test.cpp", "real"), ("_kernel_test.cpp", "kernel"),
                 ("_data_test.cpp", "data"), ("_golden.cpp", "golden"),
                 ("_test.cpp", "unit"), ("_test.h", "unit"), ("_bench.cpp", "bench"),
                 ("_fuzz.cpp", "fuzz"), ("_contract.cpp", "contract")]
TEST_ROLES = {"unit", "sim", "fuzz", "contract", "golden"}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')


class Rules:
    def __init__(self, path):
        self.layers, self.headers, self.banned, self.math = {}, set(), [], set()
        self.test_allowed = []
        for line in path.read_text().splitlines():
            word, _, rest = line.strip().partition(" ")
            if word == "layer":
                name, _, deps = rest.partition(":")
                self.layers[name.strip()] = deps.split()
            elif word == "header":
                self.headers.add(rest.strip())
            elif word == "banned":
                self.banned.append(re.compile(rest.strip()))
            elif word == "test-allowed":
                self.test_allowed.append(re.compile(rest.strip()))
            elif word == "math":
                self.math.add(rest.strip())

    def reachable(self, name):
        seen, todo = set(), list(self.layers.get(name, []))
        while todo:
            dep = todo.pop()
            if dep not in seen:
                seen.add(dep)
                todo.extend(self.layers.get(dep, []))
        return seen | {"platform"}


def classify(rel, platform):
    """Return (component, role, bound, state) for a path relative to the repository root."""
    parts = rel.split("/")
    name = parts[-1]
    role = next((r for suffix, r in ROLE_SUFFIXES if name.endswith(suffix)), "source")
    component, exempt = None, False
    if parts[0] == "darkstar" and len(parts) > 2:
        component = parts[1]
    elif parts[0] == "platform":
        component = "platform"
        if parts[1] == "real" or parts[1:3] == ["test", "real"]:
            exempt = True
        if rel == "platform/common/src/Assert.cpp":
            exempt = True
    elif parts[0] == "tests":
        component = "tests"
        exempt = parts[1] in ("real", "genmc")
    elif parts[0] == "apps":
        # Only a program's own main.cpp is exempt. The rest of apps/ is bound.
        component = "apps"
        exempt = len(parts) == 3 and name == "main.cpp"
    else:
        return None  # testkit and anything fetched are not bound
    if role in ("real", "kernel", "data", "bench") or (role == "contract" and platform != "sim"):
        exempt = True
    bound = not exempt
    state = bound and role == "source" and component not in ("tests",)
    return component, role, bound, state


def owner_of(include):
    """Which component a darkstar/... include belongs to, and whether it is internal."""
    parts = include.split("/")
    return parts[1], len(parts) > 3 and parts[2] == "internal"


def check_includes(root, rel, component, role, platform, rules, out):
    other = "real" if platform == "sim" else "sim"
    roots = [root / "platform/common", root / f"platform/{platform}", root, root / "testkit"]
    text = (root / rel).read_text(errors="replace").splitlines()
    for number, line in enumerate(text, 1):
        m = INCLUDE_RE.match(line)
        if not m:
            continue
        kind, path = m.groups()
        where = f"{rel}:{number}"
        if kind == "<":
            if path in rules.headers or (role in TEST_ROLES and path.startswith("gtest/")):
                continue
            if path.startswith("dhft/") and "darkstar_hft" in rules.reachable(component):
                continue
            out.append(f"header {where} <{path}> is not on the allowlist")
            continue
        if path.startswith("./") or path.startswith("../"):
            out.append(f"include {where} \"{path}\" is relative")
            continue
        if any(part in (".", "..") for part in path.split("/")):
            out.append(f"include {where} \"{path}\" contains . or .. segments")
            continue
        if not path.startswith("darkstar/"):
            out.append(f"include {where} \"{path}\" is not a darkstar/... path under an include root")
            continue
        if not any((r / path).exists() for r in roots):
            if (root / f"platform/{other}" / path).exists():
                out.append(f"include {where} \"{path}\" exists only in the other platform ({other})")
            else:
                out.append(f"include {where} \"{path}\" does not resolve under an include root")
            continue
        # A test header may use GoogleTest and testkit, so only tests may include it
        if path.endswith("_test.h") and role == "source" and component != "tests":
            out.append(f"include {where} \"{path}\": only tests may include a test header")
            continue
        owner, internal = owner_of(path)
        if owner == component:
            continue
        if owner == "testkit":
            if role not in TEST_ROLES and component != "tests":
                out.append(f"include {where} \"{path}\": only tests may use testkit")
            continue
        if internal:
            out.append(f"include {where} \"{path}\" is in another component's internal/")
            continue
        if component == "tests":
            continue
        if owner not in rules.reachable(component):
            out.append(f"include {where} \"{path}\": {component} may not use {owner}")


def tool(*command):
    """Run one LLVM tool; any failure of the tool fails the check rather than passing silently."""
    return subprocess.run([*command], capture_output=True, text=True, check=True).stdout


def undefined(obj):
    names = []
    for line in tool(NM, "-u", "-C", str(obj)).splitlines():
        line = line.strip()
        if line.startswith("U "):
            names.append(line[2:].strip())
    return names


def check_symbols(rel, obj, role, rules, out):
    for name in undefined(obj):
        base = name.split("@")[0]
        if role in TEST_ROLES and any(p.fullmatch(base) for p in rules.test_allowed):
            continue
        for pattern in rules.banned:
            if pattern.fullmatch(base):
                out.append(f"symbol {rel} calls {base}")
                break
        plain = re.sub(r"[fl]$", "", base) if base not in LIBM else base
        if (base in LIBM or plain in LIBM) and base not in rules.math and plain not in rules.math:
            out.append(f"math {rel} calls {base}, whose result depends on the processor")


def check_instructions(rel, obj, out):
    found = set()
    for line in tool(OBJDUMP, "-d", "--no-show-raw-insn", str(obj)).splitlines():
        fields = line.split("\t")
        if len(fields) >= 2:
            mnemonic = fields[1].strip().split(" ")[0]
            if mnemonic == "int" and len(fields) > 2 and "$0x80" in fields[2]:
                found.add("int $0x80")
                continue
            # AT&T syntax may add a size suffix: rdrandq.
            for name in (mnemonic, mnemonic[:-1]):
                if name in INSTRUCTIONS:
                    found.add(name)
                    break
    for mnemonic in sorted(found):
        out.append(f"instruction {rel} contains {mnemonic}")


# SHF_WRITE sections the loader fills at startup and nothing writes after, so they hold no state.
ALLOWED_WRITABLE = re.compile(r"^\.data\.(rel\.ro|DW\.ref)")
STATE_TYPES = {"Object", "TLS"}


def check_state(rel, obj, out):
    for entry in json.loads(tool(READELF, "--elf-output-style=JSON", "-S", "-s", str(obj))):
        member = re.search(r"\(([^()]*)\)$", entry["FileSummary"]["File"])
        where = f"{rel}({member.group(1)})" if member else rel
        writable = set()
        for item in entry["Sections"]:
            section = item["Section"]
            name = section["Name"]["Name"] if isinstance(section["Name"], dict) else section["Name"]
            flags = {f["Name"] for f in section.get("Flags", {}).get("Flags", [])}
            if "SHF_WRITE" in flags and not ALLOWED_WRITABLE.match(name):
                writable.add(section["Index"])
        for item in entry["Symbols"]:
            symbol = item["Symbol"]
            if symbol["Type"]["Name"] in STATE_TYPES and symbol["Section"]["Value"] in writable:
                out.append(f"state {where} holds writable {symbol['Name']['Name']} "
                           f"in {symbol['Section']['Name']}")
    for name in undefined(obj):
        if name in ("__cxa_guard_acquire", "__tls_get_addr"):
            out.append(f"state {rel} uses {name}")


def library_targets(build, rules):
    """The libraries code bound by the bans is compiled into: each component's and the platform's."""
    names = {"darkstar_platform", "darkstar_platform_common"}
    for line in (build / "darkstar_depends.txt").read_text().splitlines():
        names.add("darkstar_" + line.partition(":")[0].strip())
    return names


def check_depends(build, rules, out):
    for line in (build / "darkstar_depends.txt").read_text().splitlines():
        name, _, deps = line.partition(":")
        name = name.strip()
        # Every component links the platform, so DEPENDS never names it.
        allowed = sorted(d for d in rules.layers.get(name, ["<missing>"]) if d != "platform")
        declared = sorted(deps.split())
        if declared != allowed:
            out.append(f"include {name} DEPENDS {declared} disagrees with layers.txt {allowed}")


def headers_to_scan(root):
    for top in ("darkstar", "platform/common", "platform/sim", "tests/sim"):
        base = root / top
        if base.exists():
            yield from sorted(base.rglob("*.h"))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=pathlib.Path)
    parser.add_argument("--build", required=True, type=pathlib.Path)
    parser.add_argument("--allow-missing-dhft", action="store_true",
                        help="do not require the engine library (fixtures that have none)")
    args = parser.parse_args(argv)
    root, build = args.root.resolve(), args.build.resolve()
    rules = Rules(root / "cmake/layers.txt")
    cache = (build / "CMakeCache.txt").read_text()
    platform = re.search(r"^DARKSTAR_PLATFORM:\w+=(\w+)", cache, re.M).group(1)
    out = []
    check_depends(build, rules, out)

    entries = json.loads((build / "compile_commands.json").read_text())
    sources = []
    for entry in entries:
        path = pathlib.Path(entry["file"]).resolve()
        try:
            rel = path.relative_to(root).as_posix()
        except ValueError:
            continue
        obj = pathlib.Path(entry["directory"]) / entry["output"]
        target = re.search(r"CMakeFiles/([^/]+)\.dir/", entry["output"])
        sources.append((rel, obj, target.group(1) if target else ""))

    scanned = set()
    libraries = library_targets(build, rules)
    for rel, _, target in sources:
        scanned.add(rel)
        kind = classify(rel, platform)
        if rel.startswith("darkstar/") and rel.count("/") == 1:
            out.append(f"role {rel} lies outside any component folder")
        elif kind and kind[1] != "source" and target in libraries:
            out.append(f"role {rel} is a {kind[1]} file compiled into the library {target}")
    for header in headers_to_scan(root):
        scanned.add(header.relative_to(root).as_posix())
    for rel in sorted(scanned):
        kind = classify(rel, platform)
        if kind and kind[2]:
            check_includes(root, rel, kind[0], kind[1], platform, rules, out)

    objects = 0
    for rel, obj, _ in sources:
        kind = classify(rel, platform)
        if not kind or not kind[2]:
            continue
        objects += 1
        check_symbols(rel, obj, kind[1], rules, out)
        check_instructions(rel, obj, out)
        if kind[3]:
            check_state(rel, obj, out)
    hft = build / "_deps/darkstar_hft-build/libdhft.a"
    if hft.exists():
        objects += 1
        check_state("libdhft.a", hft, out)
    elif not args.allow_missing_dhft:
        out.append("state libdhft.a is not built: build the dhft target before the check")

    for line in out:
        print(line)
    if out:
        return 1
    print(f"layers: clean ({len(scanned)} files, {objects} objects)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
