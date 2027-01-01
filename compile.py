#!/usr/bin/env python3
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path


def run(cmd, cwd, env=None):
    print("+", " ".join(cmd))
    proc = subprocess.run(cmd, cwd=cwd, env=env)
    if proc.returncode != 0:
        raise SystemExit(proc.returncode)


def main():
    parser = argparse.ArgumentParser(description="Build and test KidNet (C17/GTK4).")
    parser.add_argument("--jobs", "-j", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--clean", action="store_true", help="Run make clean first")
    parser.add_argument("--test", action="store_true", help="Run unit tests")
    parser.add_argument("--sanitizer", action="store_true", help="Run sanitizer tests")
    parser.add_argument("--headless-smoke", action="store_true", help="Run automated UI smoke test (opens a window briefly)")
    parser.add_argument("--all", action="store_true", help="Build, unit tests, sanitizer tests, and UI smoke")
    args = parser.parse_args()

    root = Path(__file__).resolve().parent
    if shutil.which("make") is None:
        print("error: make not found", file=sys.stderr)
        return 2
    if shutil.which("pkg-config") is None:
        print("warning: pkg-config not found; build may fail unless defaults work", file=sys.stderr)

    env = os.environ.copy()
    jobs = str(max(1, args.jobs))
    if args.clean:
        run(["make", "clean"], root, env)
    run(["make", f"-j{jobs}"], root, env)

    do_test = args.test or args.all
    do_san = args.sanitizer or args.all
    do_smoke = args.headless_smoke or args.all

    if do_test:
        run(["make", "test"], root, env)
    if do_san:
        run(["make", "test-sanitizer"], root, env)
    if do_smoke:
        run(["make", "test-ui-smoke"], root, env)

    print("Build completed successfully.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
