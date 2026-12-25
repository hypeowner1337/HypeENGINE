#!/usr/bin/env python3
"""Run the registered Windows test commands explicitly, optionally via Wine.
CMake/CTest is used only to enumerate commands; not a native-Windows CTest claim.
Build first with BUILD_TESTING=ON. Test fixtures are temporary as in tests/*.c.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', type=Path, required=True)
ap.add_argument('--runner', type=Path)
ap.add_argument('--report', type=Path, required=True)
a = ap.parse_args()
r = subprocess.run(['ctest', '--test-dir', str(a.build), '--show-only=json-v1'],
                   capture_output=True, text=True, check=True)
spec = json.loads(r.stdout)
lines = ['Explicit Windows test executables under Wine; NOT native Windows acceptance.'
         if a.runner else 'Registered Windows test executables invoked explicitly.']
failed = 0
for test in spec['tests']:
    command = test['command']
    if a.runner:
        command = [str(a.runner), command[0], *[
            ('Z:' + value.replace('/', '\\')) if value.startswith('/') else value
            for value in command[1:]]]
    lines.append('\n=== ' + test['name'] + ' ===')
    result = subprocess.run(command, cwd=a.build, capture_output=True, text=True,
                            env=dict(os.environ, LANG='C.UTF-8', LC_ALL='C.UTF-8'), timeout=120)
    lines += [result.stdout.rstrip(), result.stderr.rstrip(), 'EXIT: ' + str(result.returncode)]
    failed += result.returncode != 0
    print(('PASS: ' if result.returncode == 0 else 'FAIL: ') + test['name'], flush=True)
lines += [f'\nRESULT: {len(spec["tests"]) - failed}/{len(spec["tests"])} commands passed; {failed} failed.']
a.report.parent.mkdir(parents=True, exist_ok=True)
a.report.write_text('\n'.join(lines) + '\n')
print(lines[-1])
raise SystemExit(bool(failed))
