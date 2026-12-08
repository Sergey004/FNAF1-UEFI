#!/usr/bin/env python3
"""
run_tests.py - the test suite of the port.

Right now it runs the golden trace comparison: the reference project's
logic and the port's logic are run over the same nights and seeds, and their
traces are compared line by line.

Usage: python3 tests/run_tests.py [--quick]
"""

import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOST_DIR = os.path.join(ROOT, "build", "host")

PORT_GOLDEN = os.path.join(HOST_DIR, "fnaf_golden")
REF_GOLDEN = os.path.join(HOST_DIR, "fnaf_golden_reference")

# One night is 535 seconds at 60 Hz.
FULL_NIGHT_TICKS = 32100

# The spec asks for every supported night and at least twenty seeds.
SEEDS = list(range(1, 21))

# The reference prints the system date on its first line; it is not part of
# the trace.
NOISE_PREFIXES = ("[sysdate]",)


def run_trace(command, night, seed, ticks):
    """Run one trace generator and return its lines."""
    result = subprocess.run(
        command + [str(night), str(seed), str(ticks)],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        check=True,
    )
    lines = result.stdout.decode("utf-8", "replace").splitlines()
    return [line for line in lines if not line.startswith(NOISE_PREFIXES)]


def compare(night, seed, ticks):
    """Return the first difference between the two traces, or None."""
    reference = run_trace([REF_GOLDEN], night, seed, ticks)
    port = run_trace([PORT_GOLDEN], night, seed, ticks)

    if len(reference) != len(port):
        return (
            "the traces have a different length: "
            "the reference has %d lines, the port has %d"
            % (len(reference), len(port))
        )

    for index, (expected, actual) in enumerate(zip(reference, port)):
        if expected != actual:
            return (
                "line %d differs:\n"
                "  reference: %s\n"
                "  port:      %s" % (index + 1, expected, actual)
            )
    return None


def main():
    quick = "--quick" in sys.argv

    missing = [path for path in (PORT_GOLDEN, REF_GOLDEN) if not os.path.isfile(path)]
    if missing:
        for path in missing:
            print("missing: %s" % path, file=sys.stderr)
        print("run 'make host reference' first", file=sys.stderr)
        return 1

    nights = [1, 2, 3, 4, 5, 6, 7]
    ticks = 600 if quick else FULL_NIGHT_TICKS

    failures = 0
    checks = 0

    for night in nights:
        for seed in SEEDS:
            difference = compare(night, seed, ticks)
            checks += 1
            if difference is not None:
                failures += 1
                print(
                    "FAIL night %d seed %d: %s" % (night, seed, difference),
                    file=sys.stderr,
                )

    if failures:
        print(
            "%d of %d golden traces differ" % (failures, checks), file=sys.stderr
        )
        return 1

    print("all %d golden traces match" % checks)

    # The mixer tests.
    mixer = os.path.join(HOST_DIR, "fnaf_test_mixer")
    if os.path.isfile(mixer):
        result = subprocess.run([mixer], stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT)
        sys.stdout.write(result.stdout.decode("utf-8", "replace"))
        if result.returncode != 0:
            return 1
    else:
        print("the mixer tests were not built", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
