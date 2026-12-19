#!/usr/bin/env python3
"""Mutation testing and planted faults, always on a scratch copy, never on the working files.

mutate: plant one mutation at a time in --file and run --test; every mutant must make it fail.
plant:  apply --patch to a scratch copy, build --preset (or none), run --test; it must fail.
        --expect build-failure says the planted fault must stop the build itself (a warning gate);
        otherwise a patch that does not build is reported as such, never as caught.
Before any fault, mutate runs --test on every copy and plant builds its copy and, unless a build
failure is expected, runs --test there. A test that fails or times out without the fault (a shell
syntax error, a broken command) or a copy that does not build proves nothing and is reported, never
counted as caught. So is a test command the shell cannot find or execute (exit 127 or 126)."""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
SKIP = {".git", "build", "__pycache__"}
SCRATCH = pathlib.Path("/tmp/darkstar-mutate")


def share_gtest_headers(root):
    """Copies leave out build/, so tests that need GoogleTest's headers would skip in every copy;
    point them at the original build's headers unless the caller already chose some."""
    if not os.environ.get("DARKSTAR_GTEST_INCLUDE"):
        found = sorted(root.glob("build/*/_deps/googletest-src/googletest/include"))
        if found:
            os.environ["DARKSTAR_GTEST_INCLUDE"] = str(found[0])


def copy_tree(root, dest):
    shutil.copytree(root, dest, ignore=lambda d, names: [n for n in names if n in SKIP])


def masked(line, python):
    """The line with string literals and comments blanked, so operators inside them are skipped."""
    out, quote, i = [], None, 0
    while i < len(line):
        ch = line[i]
        if quote:
            out.append(" ")
            if ch == "\\":
                out.append(" ")
                i += 1
            elif ch == quote:
                quote = None
        elif ch in "\"'":
            quote = ch
            out.append(" ")
        elif (python and ch == "#") or (not python and line.startswith("//", i)):
            out.extend(" " * (len(line) - i))
            break
        else:
            out.append(ch)
        i += 1
    return "".join(out)


def operators(python):
    ops = [
        ("compare", r"==", "!="), ("compare", r"!=", "=="),
        ("compare", r"<=", ">"), ("compare", r">=", "<"),
        ("compare", r"(?<=\s)<(?=\s)", ">="), ("compare", r"(?<=\s)>(?=\s)", "<="),
        ("off_by_one", r"(?<![\w.])\d+(?![\w.])", None),
    ]
    if python:
        ops += [("condition", r"(?<=\bif )(.+)(?=:\s*$)", "False"),
                ("condition", r"(?<=\belif )(.+)(?=:\s*$)", "False"),
                ("logic", r"\band\b", "or"), ("logic", r"\bor\b", "and"),
                ("boolean", r"\bTrue\b", "False"), ("boolean", r"\bFalse\b", "True")]
    else:
        ops += [("condition", r"(?<=\bif \()(.+)(?=\)\s*\{?\s*$)", "false"),
                ("logic", r"&&", "||"), ("logic", r"\|\|", "&&"),
                ("boolean", r"\btrue\b", "false"), ("boolean", r"\bfalse\b", "true")]
    return ops


def mutants(path, text):
    python = path.suffix == ".py"
    in_docstring = False
    for number, line in enumerate(text.splitlines(keepends=True), 1):
        stripped = line.strip()
        if python and stripped.count('"""') % 2 == 1:
            in_docstring = not in_docstring
            continue
        if in_docstring or stripped.startswith(("#", "//", "import ", "from ", "#include")):
            continue
        view = masked(line.rstrip("\n"), python)
        for name, pattern, replacement in operators(python):
            for m in re.finditer(pattern, view):
                new = str(int(m.group(0)) + 1) if replacement is None else replacement
                mutated = line[:m.start()] + new + line[m.end():]
                yield f"{number}:{m.start() + 1}:{name}", number, mutated


def run_bounded(command, cwd, timeout):
    """Runs a shell command in its own session; past the timeout the whole session is killed, so a
    hung test leaves no child behind. Returns (exit code or None for a timeout, output)."""
    # Python's whole second bytecode cache could run old code after an edit within the same second
    env = {**os.environ, "PYTHONDONTWRITEBYTECODE": "1"}
    process = subprocess.Popen(command, shell=True, cwd=cwd, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, start_new_session=True, env=env)
    try:
        output, _ = process.communicate(timeout=timeout)
        return process.returncode, output
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)
        output, _ = process.communicate()
        return None, output + f"\ntimed out after {timeout} s\n"


NOT_RUN = (126, 127)  # the shell could not execute or find the test command
NOT_RUN_MESSAGE = "the test command did not run: not caught, fix the command"
FAILS_ALONE = "the test fails without the planted fault: not caught, fix the test command"
TIMES_OUT_ALONE = ("the test times out without the planted fault: not caught, "
                   "fix it or raise --timeout")
NO_BUILD_ALONE = "the copy does not build without the planted fault: not caught, fix the build"


def control(command, cwd, timeout, log=None):
    """Runs the test on an unchanged copy. Returns None if it passed, else the message to print."""
    code, output = run_bounded(command, cwd, timeout)
    if log is not None:
        log.append(output)
    if code in NOT_RUN:
        return NOT_RUN_MESSAGE
    if code is None:
        return TIMES_OUT_ALONE
    return None if code == 0 else FAILS_ALONE


def run_test(command, cwd, timeout):
    """True if the test failed, False if it passed, None if it never ran."""
    code, _ = run_bounded(command, cwd, timeout)
    return None if code in NOT_RUN else code != 0


def cmd_mutate(args):
    root = args.root.resolve()
    share_gtest_headers(root)
    target = (root / args.file).resolve()
    rel = target.relative_to(root).as_posix()
    text = target.read_text()
    lines = text.splitlines(keepends=True)
    reviewed = set()
    if args.reviewed:
        for line in args.reviewed.read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                reviewed.add(line.split()[0])
    todo = [(f"{rel}:{ident}", number, mutated) for ident, number, mutated in mutants(target, text)]
    SCRATCH.mkdir(parents=True, exist_ok=True)
    base = pathlib.Path(tempfile.mkdtemp(prefix=f"{os.getpid()}-", dir=SCRATCH))
    copies = []
    for j in range(args.jobs):
        dest = base / f"copy{j}"
        copy_tree(root, dest)
        copies.append(dest)

    def one(item, copy):
        ident, number, mutated = item
        path = copy / rel
        changed = lines[:number - 1] + [mutated] + lines[number:]
        path.write_text("".join(changed))
        try:
            return ident, run_test(args.test, copy, args.timeout)
        finally:
            path.write_text(text)

    results = []
    try:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            checks = pool.map(lambda copy: control(args.test, copy, args.timeout), copies)
            for failed_alone in checks:
                if failed_alone:
                    print(failed_alone)
                    return 2
            futures = []
            for index, item in enumerate(todo):
                futures.append(pool.submit(one, item, copies[index % args.jobs]))
                if len(futures) == args.jobs or index == len(todo) - 1:
                    results.extend(f.result() for f in futures)
                    futures = []
    finally:
        shutil.rmtree(base, ignore_errors=True)
    if any(killed is None for _, killed in results):
        print(NOT_RUN_MESSAGE)
        return 2
    survivors = 0
    for ident, killed in results:
        if killed:
            print(f"killed {ident}")
        elif ident in reviewed:
            print(f"reviewed {ident}")
        else:
            print(f"survived {ident}")
            survivors += 1
    killed_count = sum(1 for _, k in results if k)
    print(f"mutants={len(results)} killed={killed_count} survived={survivors} "
          f"reviewed={len(results) - killed_count - survivors}")
    return 1 if survivors else 0


def fetched_sources(root, preset):
    """Reuse the main build's fetched sources, so a scratch build downloads nothing."""
    flags = []
    deps = root / "build" / preset / "_deps"
    cache = root / "build" / preset / "CMakeCache.txt"
    local = {}
    if cache.exists():
        for line in cache.read_text().splitlines():
            m = re.match(r"FETCHCONTENT_SOURCE_DIR_(\w+):\w+=(.+)", line)
            if m and m.group(2):
                local[m.group(1)] = m.group(2)
    for src in sorted(deps.glob("*-src")) if deps.exists() else []:
        name = src.name[:-4].upper()
        flags.append(f"-DFETCHCONTENT_SOURCE_DIR_{name}={local.get(name, src)}")
    for name, path in local.items():
        if not any(f.startswith(f"-DFETCHCONTENT_SOURCE_DIR_{name}=") for f in flags):
            flags.append(f"-DFETCHCONTENT_SOURCE_DIR_{name}={path}")
    return flags


def cmd_plant(args):
    root = args.root.resolve()
    share_gtest_headers(root)
    SCRATCH.mkdir(parents=True, exist_ok=True)
    base = pathlib.Path(tempfile.mkdtemp(prefix=f"{os.getpid()}-", dir=SCRATCH))
    copy = base / "copy"
    log = []
    def build():
        if args.preset != "none":
            preset = ["cmake", "--preset", args.preset, *fetched_sources(root, args.preset)]
            configure = subprocess.run(preset, cwd=copy, capture_output=True, text=True)
            made = subprocess.run(["cmake", "--build", "--preset", args.preset], cwd=copy,
                                  capture_output=True, text=True)
            log.append(configure.stdout + configure.stderr + made.stdout + made.stderr)
            if configure.returncode != 0 or made.returncode != 0:
                return False
        if args.build:
            made = subprocess.run(args.build, shell=True, cwd=copy, capture_output=True, text=True)
            log.append(made.stdout + made.stderr)
            return made.returncode == 0
        return True

    try:
        copy_tree(root, copy)
        if not build():
            print(NO_BUILD_ALONE)
            return 2
        if args.expect != "build-failure":
            failed_alone = control(args.test, copy, args.timeout, log)
            if failed_alone:
                print(failed_alone)
                return 2
        patch = subprocess.run(["patch", "-p1", "--forward", "-i", str(args.patch.resolve())],
                               cwd=copy, capture_output=True, text=True)
        log.append(patch.stdout + patch.stderr)
        if patch.returncode != 0:
            print("patch did not apply")
            return 2
        built = build()
        if args.expect == "build-failure":
            print("caught (build failed)" if not built else "NOT caught (it built)")
            return 0 if not built else 1
        if not built:
            print("the patched copy does not build: not caught, fix the patch")
            return 2
        code, output = run_bounded(args.test, copy, args.timeout)
        log.append(output)
        if code is None:
            print("caught (test timed out)")
            return 0
        if code in NOT_RUN:
            print(NOT_RUN_MESSAGE)
            return 2
        if code != 0:
            print("caught (test failed)")
            return 0
        print("NOT caught")
        return 1
    finally:
        if args.log:
            args.log.write_text("\n".join(log))
        shutil.rmtree(base, ignore_errors=True)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="mode", required=True)
    m = sub.add_parser("mutate")
    m.add_argument("--file", required=True)
    m.add_argument("--test", required=True)
    m.add_argument("--reviewed", type=pathlib.Path)
    m.add_argument("--jobs", type=int, default=1)
    p = sub.add_parser("plant")
    p.add_argument("--patch", required=True, type=pathlib.Path)
    p.add_argument("--preset", required=True)
    p.add_argument("--test", required=True)
    p.add_argument("--log", type=pathlib.Path)
    p.add_argument("--expect", choices=["test-failure", "build-failure"], default="test-failure")
    p.add_argument("--build", help="a build command run after the preset's build, if any")
    for s in (m, p):
        s.add_argument("--root", type=pathlib.Path, default=HERE.parent)
        s.add_argument("--timeout", type=int, default=1800)
    args = parser.parse_args(argv)
    return cmd_mutate(args) if args.mode == "mutate" else cmd_plant(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
