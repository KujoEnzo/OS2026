#!/usr/bin/env python3
"""Bound the legacy readline wait; the original grader still checks all output.

The Lab5 init task idles after reaping its children. The legacy grader waits
for readline, which a successful kernel never calls. Observe its existing
completion marker, then end this GDB session so grade.sh can check the log.
"""
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

proc = subprocess.Popen(["gdb-multiarch", *sys.argv[1:]])
deadline = time.monotonic() + 30
log = Path(".qemu.out")
try:
    while proc.poll() is None and time.monotonic() < deadline:
        text = log.read_text(errors="replace") if log.exists() else ""
        if "init check memory pass." in text or "kernel panic at" in text:
            break
        time.sleep(0.05)
finally:
    if proc.poll() is None:
        proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    if log.exists() and os.environ.get("B_GRADE_LOGS"):
        text = log.read_text(errors="replace")
        match = re.search(r'kernel_execve:.*name = "([\w]+)"', text)
        dest = Path(os.environ["B_GRADE_LOGS"])
        dest.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(log, dest / f"grade-{match[1] if match else 'unknown'}-qemu.log")
