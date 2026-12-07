#!/usr/bin/env python3
"""run_tests.py -- compile every KPL test program and compare its output.

For each tests/kpl/exampleN.kpl the runner

  1. compiles it with kplc into a temporary .s file,
  2. runs the .s with tools/rvsim.py, feeding tests/in/exampleN.txt as stdin
     when that file exists,
  3. compares the output with tests/expected/exampleN.txt.

The comparison is exact, byte for byte, because the point of the assignment
is that the RISC-V backend produces exactly the output of the reference
stack machine. A trailing newline difference is therefore a failure.

Why rvsim and not RARS
----------------------
RARS reads standard input through its console, so a redirected or piped
stdin is not seen by `ecall 5` (ReadInt): even a two line probe fails with
"invalid integer input". Programmes without input can be checked with RARS
by hand -- and the four such cases in tests/kpl give the same output in
RARS and in rvsim, which is what validates the interpreter.

Options:
    --rars PATH     also run each program under RARS and report a mismatch
                    when the two engines disagree (input tests are skipped,
                    RARS cannot read a piped stdin)
    --regenerate    rewrite tests/expected/*.txt from the current output,
                    to be used only after reviewing the new output by hand
    -q / --quiet    only print the summary
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = os.path.join(ROOT, "tests")
KPL_DIR = os.path.join(TESTS, "kpl")
IN_DIR = os.path.join(TESTS, "in")
EXPECTED_DIR = os.path.join(TESTS, "expected")
COMPILER = os.path.join(ROOT, "src", "kplc.exe")
COMPILER_UNIX = os.path.join(ROOT, "src", "kplc")
SIMULATOR = os.path.join(ROOT, "tools", "rvsim.py")


def find_compiler():
    for candidate in (COMPILER, COMPILER_UNIX):
        if os.path.exists(candidate):
            return candidate
    return None


def collect_tests():
    """Every exampleN.kpl, ordered by N so the report reads naturally."""
    found = []
    for name in os.listdir(KPL_DIR):
        if not name.endswith(".kpl"):
            continue
        stem = os.path.splitext(name)[0]
        found.append((stem, os.path.join(KPL_DIR, name)))

    def order(item):
        stem = item[0]
        digits = "".join(character for character in stem if character.isdigit())
        return (int(digits) if digits else 0, stem)

    return sorted(found, key=order)


def read_text(path):
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def run_program(program, stdin_path, extra_args):
    command = [sys.executable, SIMULATOR, program] + extra_args
    if stdin_path is not None:
        command += ["--stdin", stdin_path]
    completed = subprocess.run(command, capture_output=True, text=True)
    return completed.returncode, completed.stdout, completed.stderr


def run_rars(rars, program):
    completed = subprocess.run(
        ["java", "-jar", rars, program], capture_output=True, text=True
    )
    # RARS prints a banner and its own messages on the same stream.
    lines = completed.stdout.splitlines()
    keep = [line for line in lines if not line.startswith("RARS 1.6")]
    keep = [line for line in keep if line.strip() != ""]
    keep = [line for line in keep if "Program terminated" not in line]
    return "\n".join(keep)


def describe(text):
    """A compact, readable rendering of a difference."""
    if text == "":
        return "<empty>"
    escaped = text.replace("\r", "\\r").replace("\n", "\\n")
    if len(escaped) > 220:
        escaped = escaped[:220] + "..."
    return escaped


def main():
    parser = argparse.ArgumentParser(add_help=True)
    parser.add_argument("--rars", default=None, help="path to rars.jar")
    parser.add_argument("--regenerate", action="store_true",
                        help="rewrite tests/expected from the current output")
    parser.add_argument("-q", "--quiet", action="store_true")
    options = parser.parse_args()

    compiler = find_compiler()
    if compiler is None:
        print("compiler not found -- build it first:  cd src && make")
        return 2

    os.makedirs(EXPECTED_DIR, exist_ok=True)
    temporary = tempfile.mkdtemp(prefix="kpl-test-")
    failures = []
    passes = 0

    try:
        for stem, source in collect_tests():
            assembly = os.path.join(temporary, stem + ".s")
            expected_path = os.path.join(EXPECTED_DIR, stem + ".txt")
            stdin_path = os.path.join(IN_DIR, stem + ".txt")
            if not os.path.exists(stdin_path):
                stdin_path = None

            compiled = subprocess.run(
                [compiler, source, assembly], capture_output=True, text=True
            )
            if compiled.returncode != 0 or not os.path.exists(assembly):
                failures.append((stem, "compile error: " + describe(
                    (compiled.stdout + compiled.stderr).strip())))
                continue

            code, output, error = run_program(assembly, stdin_path, [])
            if code != 0:
                failures.append((stem, "simulation error: " + describe(error.strip())))
                continue

            if options.regenerate:
                with open(expected_path, "w", encoding="utf-8", newline="") as handle:
                    handle.write(output)
                if not options.quiet:
                    print("regenerated %s" % os.path.join("tests", "expected", stem + ".txt"))
                passes += 1
                continue

            if not os.path.exists(expected_path):
                failures.append((stem, "no expected output at %s" %
                                 os.path.join("tests", "expected", stem + ".txt")))
                continue

            expected = read_text(expected_path)
            if output != expected:
                failures.append((stem, "output differs\n    expected: %s\n    actual:   %s"
                                 % (describe(expected), describe(output))))
                continue

            if options.rars is not None:
                # Every generated file must at least assemble with the real
                # RARS assembler, including the ones whose input RARS cannot
                # read. `a` is assemble only, no simulation.
                assembled = subprocess.run(
                    ["java", "-jar", options.rars, "a", assembly],
                    capture_output=True, text=True
                )
                complaint = (assembled.stdout + assembled.stderr)
                if "Error" in complaint or "error" in complaint:
                    failures.append((stem, "RARS rejected the assembly:\n"
                                     "    " + describe(complaint.strip())))
                    continue

            if options.rars is not None and stdin_path is None:
                reference = run_rars(options.rars, assembly)
                if reference.strip() != output.strip():
                    failures.append((stem, "RARS disagrees with rvsim\n"
                                     "    RARS:  %s\n    rvsim: %s"
                                     % (describe(reference), describe(output))))
                    continue

            passes += 1
            if not options.quiet:
                print("PASS  %s" % stem)
    finally:
        shutil.rmtree(temporary, ignore_errors=True)

    for stem, reason in failures:
        print("FAIL  %s -- %s" % (stem, reason))

    total = passes + len(failures)
    print("\n%d/%d passed" % (passes, total))
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
