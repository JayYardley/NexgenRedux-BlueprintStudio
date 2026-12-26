#!/usr/bin/env python3
"""Run the quick Studio checks: no compiler needed. Usage: python3 check.py"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ENGINE = HERE.parents[1]
NEEDS_EXTRAS = ("browser", "debug_bridge", "remote_trace")


def commands():
    node = shutil.which("node")
    py = sys.executable
    if shutil.which("cmake"):
        yield "self contained", ["cmake", f"-DROOT={ENGINE}", "-P", str(ENGINE / "cmake/CheckSelfContained.cmake")]
    for script in ("generate_catalog.py", "generate_native_catalog.py"):
        yield script, [py, str(HERE / script), "--check"]
    for script in ("test_deploy_xbox.py", "test_xemu_evidence.py"):
        yield script, [py, str(HERE / script)]
    if not node:
        print("SKIP  JavaScript checks: Node.js 18 or newer is not installed")
        return
    yield "examples", [node, str(HERE / "make_examples.js"), "--check"]
    for test in sorted(HERE.glob("test_*.js")):
        if not any(word in test.name for word in NEEDS_EXTRAS):
            yield test.name, [node, str(test)]


def main():
    failed = []
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    for name, command in commands():
        run = subprocess.run(command, cwd=HERE, env=env, capture_output=True, text=True)
        print(f"{'ok  ' if run.returncode == 0 else 'FAIL'}  {name}")
        if run.returncode:
            failed.append(name)
            print(run.stdout[-3000:] + run.stderr[-3000:])
    print(f"\n{len(failed)} failed" if failed else "\nAll quick checks passed.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
