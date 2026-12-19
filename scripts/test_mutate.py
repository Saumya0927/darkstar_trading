"""Self-tests of mutate.py on a tiny Python fixture."""

import os
import pathlib
import subprocess
import sys
import tempfile
import textwrap
import time
import unittest

MUTATE = pathlib.Path(__file__).resolve().parent / "mutate.py"

CALC = textwrap.dedent("""\
    def max3(a, b, c):
        best = a
        if b > best:
            best = b
        if c > best:
            best = c
        return best
""")

GOOD_TEST = textwrap.dedent("""\
    import unittest
    from calc import max3

    class Max3(unittest.TestCase):
        def test_each_position(self):
            self.assertEqual(max3(3, 2, 1), 3)
            self.assertEqual(max3(1, 3, 2), 3)
            self.assertEqual(max3(1, 2, 3), 3)

    unittest.main()
""")

USELESS_TEST = "import calc\n"


def make_tree(tmp, test):
    root = pathlib.Path(tmp)
    (root / "calc.py").write_text(CALC)
    (root / "test_calc.py").write_text(test)
    return root


def run(*args):
    return subprocess.run([sys.executable, str(MUTATE), *args], capture_output=True, text=True)


def running(pid):
    # A killed orphan stays a zombie when process 1 never reaps, as in a container without an init.
    try:
        stat = pathlib.Path(f"/proc/{pid}/stat").read_text()
    except (FileNotFoundError, ProcessLookupError):
        return False
    return stat.rsplit(")", 1)[1].split()[0] != "Z"


class Mutate(unittest.TestCase):
    def test_good_test_kills_every_mutant(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            result = run("mutate", "--root", str(root), "--file", "calc.py",
                         "--test", f"{sys.executable} test_calc.py")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("killed calc.py:3:", result.stdout)
        self.assertIn("compare", result.stdout)
        self.assertIn("condition", result.stdout)
        self.assertFalse([l for l in result.stdout.splitlines() if l.startswith("survived ")])

    def test_useless_test_leaves_survivors(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, USELESS_TEST)
            result = run("mutate", "--root", str(root), "--file", "calc.py",
                         "--test", f"{sys.executable} test_calc.py")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("survived calc.py:3:", result.stdout)

    def test_reviewed_survivor_is_accepted(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, USELESS_TEST)
            first = run("mutate", "--root", str(root), "--file", "calc.py",
                        "--test", f"{sys.executable} test_calc.py")
            ids = [line.split()[1] for line in first.stdout.splitlines()
                   if line.startswith("survived ")]
            reviewed = root / "reviewed.txt"
            reviewed.write_text("".join(f"{i} reviewed in the self-test\n" for i in ids))
            second = run("mutate", "--root", str(root), "--file", "calc.py",
                         "--test", f"{sys.executable} test_calc.py", "--reviewed", str(reviewed))
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)

    def test_plant_reports_caught_and_not_caught(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            breaking = root / "breaking.patch"
            breaking.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,4 +1,4 @@
                 def max3(a, b, c):
                     best = a
                -    if b > best:
                +    if b < best:
                         best = b
            """))
            harmless = root / "harmless.patch"
            harmless.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                 def max3(a, b, c):
                -    best = a
                +    best = a  # same
            """))
            caught = run("plant", "--root", str(root), "--patch", str(breaking), "--preset", "none",
                         "--test", f"{sys.executable} test_calc.py")
            missed = run("plant", "--root", str(root), "--patch", str(harmless), "--preset", "none",
                         "--test", f"{sys.executable} test_calc.py")
            unchanged = (root / "calc.py").read_text()
        self.assertEqual(caught.returncode, 0, caught.stdout + caught.stderr)
        self.assertIn("caught (test failed)", caught.stdout)
        self.assertEqual(missed.returncode, 1, missed.stdout + missed.stderr)
        self.assertIn("NOT caught", missed.stdout)
        self.assertEqual(unchanged, CALC)

    def test_plant_whose_test_hangs_is_caught_and_leaves_nothing_running(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            harmless = root / "harmless.patch"
            harmless.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                 def max3(a, b, c):
                -    best = a
                +    best = a  # same
            """))
            pid_file = pathlib.Path(tmp) / "pids"
            # Hangs only once the patch is in so the run without it passes
            hang = (f"{sys.executable} -c \"import os, subprocess, sys, time; "
                    f"'# same' in open('calc.py').read() or sys.exit(0); "
                    f"p = subprocess.Popen(['sleep', '300']); "
                    f"open('{pid_file}', 'w').write(f'{{os.getpid()}} {{p.pid}}'); time.sleep(300)\"")
            result = run("plant", "--root", str(root), "--patch", str(harmless), "--preset", "none",
                         "--test", hang, "--timeout", "2")
            pids = [int(p) for p in pid_file.read_text().split()] if pid_file.exists() else []
            alive = []
            for pid in pids:
                for _ in range(40):
                    if not running(pid):
                        break
                    time.sleep(0.05)
                else:
                    alive.append(pid)
                    os.kill(pid, 9)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("caught (test timed out)", result.stdout)
        self.assertEqual(len(pids), 2)
        self.assertEqual(alive, [], "processes of the hung test are still running")

    def test_copies_see_the_original_build_headers(self):
        # Copies leave out build/, so the tool passes the original build's GoogleTest headers
        # through DARKSTAR_GTEST_INCLUDE.
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, textwrap.dedent("""\
                import os, sys
                sys.exit(0 if os.environ.get("DARKSTAR_GTEST_INCLUDE", "").endswith("include") else 1)
            """))
            (root / "build/debug/_deps/googletest-src/googletest/include").mkdir(parents=True)
            harmless = root / "harmless.patch"
            harmless.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                 def max3(a, b, c):
                -    best = a
                +    best = a  # same
            """))
            env = {k: v for k, v in os.environ.items() if k != "DARKSTAR_GTEST_INCLUDE"}
            result = subprocess.run([sys.executable, str(MUTATE), "plant", "--root", str(root),
                                     "--patch", str(harmless), "--preset", "none",
                                     "--test", f"{sys.executable} test_calc.py"],
                                    capture_output=True, text=True, env=env)
        # The test passes only when it sees the headers, so the harmless patch is "not caught".
        self.assertIn("NOT caught", result.stdout, result.stdout + result.stderr)

    def test_cpp_operators_are_mutated_and_killed(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            (root / "calc.cpp").write_text(textwrap.dedent("""\
                int max3(int a, int b, int c) {
                    int best = a;
                    if (b > best) {
                        best = b;
                    }
                    if (c > best && true) {
                        best = c;
                    }
                    return best;
                }
            """))
            (root / "test.cpp").write_text(textwrap.dedent("""\
                int max3(int a, int b, int c);
                int main() { return max3(3, 2, 1) == 3 && max3(1, 3, 2) == 3 && max3(1, 2, 3) == 3 ? 0 : 1; }
            """))
            result = run("mutate", "--root", str(root), "--file", "calc.cpp", "--test",
                         "clang++-21 -std=c++26 calc.cpp test.cpp -o t && ./t")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for operator in ("compare", "condition", "logic", "boolean"):
            self.assertIn(operator, result.stdout)

    def test_plant_that_does_not_compile_is_not_caught(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            broken = root / "broken.patch"
            broken.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                -def max3(a, b, c):
                +def max3(a, b, c)
                     best = a
            """))
            missed = run("plant", "--root", str(root), "--patch", str(broken), "--preset", "none",
                         "--build", f"{sys.executable} -m py_compile calc.py",
                         "--test", f"{sys.executable} test_calc.py")
            expected = run("plant", "--root", str(root), "--patch", str(broken), "--preset", "none",
                           "--build", f"{sys.executable} -m py_compile calc.py",
                           "--expect", "build-failure", "--test", "true")
        self.assertEqual(missed.returncode, 2, missed.stdout + missed.stderr)
        self.assertIn("does not build", missed.stdout)
        self.assertEqual(expected.returncode, 0, expected.stdout + expected.stderr)
        self.assertIn("caught (build failed)", expected.stdout)

    def test_plant_whose_test_cannot_run_is_not_caught(self):
        # The shell exits 127 for a missing program and 126 for one it cannot execute.
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            breaking = root / "breaking.patch"
            breaking.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,4 +1,4 @@
                 def max3(a, b, c):
                     best = a
                -    if b > best:
                +    if b < best:
                         best = b
            """))
            (root / "not_executable").write_text("#!/bin/sh\nexit 1\n")
            results = [run("plant", "--root", str(root), "--patch", str(breaking), "--preset", "none",
                           "--test", test) for test in ("./no_such_test", "./not_executable")]
        for result in results:
            self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
            self.assertIn("the test command did not run", result.stdout)
            self.assertNotIn("caught (test failed)", result.stdout)

    def test_plant_whose_test_fails_without_the_fault_is_not_caught(self):
        # A shell syntax error and a test that always fails exit nonzero with or without the patch
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            breaking = root / "breaking.patch"
            breaking.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,4 +1,4 @@
                 def max3(a, b, c):
                     best = a
                -    if b > best:
                +    if b < best:
                         best = b
            """))
            results = [run("plant", "--root", str(root), "--patch", str(breaking),
                           "--preset", "none", "--test", test) for test in ("echo ^(a|b)", "exit 3")]
        for result in results:
            self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
            self.assertIn("the test fails without the planted fault", result.stdout)
            self.assertNotIn("caught (", result.stdout)

    def test_plant_expecting_a_build_failure_needs_a_tree_that_builds(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            harmless = root / "harmless.patch"
            harmless.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                 def max3(a, b, c):
                -    best = a
                +    best = a  # same
            """))
            result = run("plant", "--root", str(root), "--patch", str(harmless), "--preset", "none",
                         "--build", "exit 1", "--expect", "build-failure", "--test", "true")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("does not build without the planted fault", result.stdout)
        self.assertNotIn("caught (", result.stdout)

    def test_mutate_whose_test_fails_unmutated_kills_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            result = run("mutate", "--root", str(root), "--file", "calc.py",
                         "--test", "echo ^(a|b)")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("the test fails without the planted fault", result.stdout)
        self.assertFalse([l for l in result.stdout.splitlines() if l.startswith("killed ")])

    def test_mutate_checks_every_copy_without_the_fault(self):
        # The test passes only in the first copy, so a check of copy0 alone would count kills
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            test = f'case "$PWD" in *copy0) {sys.executable} test_calc.py ;; *) exit 1 ;; esac'
            result = run("mutate", "--root", str(root), "--file", "calc.py", "--jobs", "2",
                         "--test", test)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("the test fails without the planted fault", result.stdout)
        self.assertFalse([l for l in result.stdout.splitlines() if l.startswith("killed ")])

    def test_plant_whose_test_times_out_without_the_fault_says_so(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            harmless = root / "harmless.patch"
            harmless.write_text(textwrap.dedent("""\
                --- a/calc.py
                +++ b/calc.py
                @@ -1,2 +1,2 @@
                 def max3(a, b, c):
                -    best = a
                +    best = a  # same
            """))
            result = run("plant", "--root", str(root), "--patch", str(harmless), "--preset", "none",
                         "--test", "sleep 5", "--timeout", "1")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("the test times out without the planted fault", result.stdout)
        self.assertNotIn("caught (", result.stdout)

    def test_mutate_whose_test_cannot_run_kills_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = make_tree(tmp, GOOD_TEST)
            result = run("mutate", "--root", str(root), "--file", "calc.py", "--test", "./no_such_test")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("the test command did not run", result.stdout)
        self.assertFalse([l for l in result.stdout.splitlines() if l.startswith("killed ")])


if __name__ == "__main__":
    unittest.main()
