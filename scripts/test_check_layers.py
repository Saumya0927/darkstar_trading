"""Self-tests of check_layers.py: each fixture case is compiled like relassert-sim, then checked."""

import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
FIXTURES = HERE / "layers_fixtures"
CHECK = HERE / "check_layers.py"
CXX = "clang++-21"
AR = "llvm-ar-21"


def gtest_include():
    if os.environ.get("DARKSTAR_GTEST_INCLUDE"):
        return os.environ["DARKSTAR_GTEST_INCLUDE"]
    found = sorted((REPO / "build").glob("*/_deps/googletest-src/googletest/include"))
    return str(found[0]) if found else None


def read_case(case_dir):
    meta = {"platform": "sim", "depends": [], "expect": [], "needs": set(), "summary": None,
            "remove": [], "target": {}}
    for line in (case_dir / "case.txt").read_text().splitlines():
        word, _, rest = line.partition(" ")
        if word == "platform":
            meta["platform"] = rest
        elif word == "depends":
            meta["depends"].append(rest)
        elif word == "expect":
            meta["expect"].append(rest)
        elif word == "needs":
            meta["needs"].add(rest)
        elif word == "summary":
            files, objects = rest.split()
            meta["summary"] = f"layers: clean ({files} files, {objects} objects)"
        elif word == "remove-object":
            meta["remove"].append(rest)
        elif word == "require-dhft":
            meta["require_dhft"] = True
        elif word == "target":
            source, _, target = rest.partition(" ")
            meta["target"][source] = target
    return meta


def compile_one(src, obj, root, platform, extra):
    obj.parent.mkdir(parents=True, exist_ok=True)
    cmd = [CXX, "-std=c++26", "-stdlib=libc++", "-O2",
           "-I", str(root / "platform/common"), "-I", str(root / f"platform/{platform}"),
           "-I", str(root), "-I", str(root / "testkit"), *extra, "-c", str(src), "-o", str(obj)]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    return cmd


def build_fixture(case_dir, work, meta):
    root = work / "root"
    build = work / "build"
    shutil.copytree(case_dir / "tree", root) if (case_dir / "tree").exists() else root.mkdir()
    (root / "cmake").mkdir(exist_ok=True)
    shutil.copy(REPO / "cmake/layers.txt", root / "cmake/layers.txt")
    build.mkdir()
    (build / "CMakeCache.txt").write_text(f"DARKSTAR_PLATFORM:STRING={meta['platform']}\n")
    (build / "darkstar_depends.txt").write_text("".join(d + "\n" for d in meta["depends"]))
    extra = []
    if "gtest" in meta["needs"]:
        include = gtest_include()
        if include is None:
            raise unittest.SkipTest("no GoogleTest headers: configure any preset first")
        extra = ["-isystem", include]
    entries = []
    for src in sorted(root.rglob("*.cpp")):
        rel = src.relative_to(root)
        target = meta["target"].get(str(rel))
        # CMake's object path names the target a source is compiled into.
        obj = build / (f"CMakeFiles/{target}.dir/{rel}.o" if target else f"obj/{rel}.o")
        cmd = compile_one(src, obj, root, meta["platform"], extra)
        entries.append({"directory": str(build), "file": str(src),
                        "output": str(obj.relative_to(build)), "command": " ".join(cmd)})
    (build / "compile_commands.json").write_text(json.dumps(entries))
    for rel in meta["remove"]:
        (build / "obj" / (rel + ".o")).unlink()
    if (case_dir / "dhft").exists():
        objs = []
        for src in sorted((case_dir / "dhft").rglob("*.cpp")):
            obj = work / "dhft_obj" / (src.name + ".o")
            compile_one(src, obj, root, meta["platform"], [])
            objs.append(str(obj))
        archive = build / "_deps/darkstar_hft-build/libdhft.a"
        archive.parent.mkdir(parents=True)
        subprocess.run([AR, "rcs", str(archive), *objs], check=True)
    return root, build


class LayerChecks(unittest.TestCase):
    def run_case(self, name):
        case_dir = FIXTURES / name
        meta = read_case(case_dir)
        with tempfile.TemporaryDirectory(prefix="layers-") as tmp:
            root, build = build_fixture(case_dir, pathlib.Path(tmp), meta)
            args = [sys.executable, str(CHECK), "--root", str(root), "--build", str(build)]
            if not (case_dir / "dhft").exists() and not meta.get("require_dhft"):
                args.append("--allow-missing-dhft")
            result = subprocess.run(args, capture_output=True, text=True)
        lines = [line for line in result.stdout.splitlines() if line and not line.startswith("layers:")]
        if meta["expect"] == ["failure"]:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
            return
        if meta["expect"] == ["none"]:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(lines, [])
            if meta["summary"]:
                self.assertIn(meta["summary"], result.stdout)
            return
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        expects = []
        for expect in meta["expect"]:
            kind, _, rest = expect.partition(" ")
            where, _, detail = rest.partition(" ")
            expects.append((kind, where, detail))
            matches = [line for line in lines
                       if line.startswith(kind + " ") and where in line and detail in line]
            self.assertTrue(matches, f"expected '{expect}' in:\n{result.stdout}{result.stderr}")
        # Every line printed must be of an expected kind about an expected file: nothing extra.
        for line in lines:
            self.assertTrue(any(line.startswith(k + " ") and w in line for k, w, _ in expects),
                            f"unexpected line: {line}")


def add_case(name):
    def test(self):
        self.run_case(name)
    setattr(LayerChecks, f"test_{name}", test)


for case in sorted(p.name for p in FIXTURES.iterdir() if p.is_dir()):
    add_case(case)

if __name__ == "__main__":
    unittest.main()
