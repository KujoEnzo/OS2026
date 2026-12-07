#!/usr/bin/env python3
"""Run real user programs in an isolated source copy; retain raw QEMU logs."""
import argparse
import json
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

CODE = Path(__file__).resolve().parents[2]
CASES = {
    "hello": "hello pass.",
    "testbss": "testbss may pass.",
    "forktest": "forktest pass.",
    "exit": "exit pass.",
    "yield": "yield pass.",
    "spin": "spin may pass.",
    "waitkill": "kill child1 ok.",
    "forktree": "all user-mode processes have quit.",
    "b_lifecycle": "b_lifecycle pass.",
    "b_oom": "b_oom pass.",
    "b_mm": "b_mm pass.",
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--logs", type=Path, default=CODE.parent / "report/logs/lab5-b")
    parser.add_argument("--cases", nargs="+", choices=CASES, default=list(CASES))
    args = parser.parse_args()
    logs = args.logs.resolve()
    logs.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory(prefix="lab5-b-") as tmp:
        work = Path(tmp) / "code"
        shutil.copytree(CODE, work, ignore=shutil.ignore_patterns("obj", "bin", "__pycache__", ".gdb.in", ".qemu.out"))
        shutil.copyfile(Path(__file__).with_name("lifecycle.c"), work / "user/b_lifecycle.c")
        shutil.copyfile(Path(__file__).with_name("oom.c"), work / "user/b_oom.c")
        # Exercise private/shared mm ownership without adding production hooks.
        proc_file = work / "kern/process/proc.c"
        source = proc_file.read_text()
        anchor = "static int\ninit_main(void *arg)\n{"
        assert source.count(anchor) == 1
        probe = Path(__file__).with_name("mm_probe.inc").read_text()
        proc_file.write_text(source.replace(anchor, probe + "\n" + anchor + "\n    b_test_mm();"))
        shutil.copyfile(work / "user/hello.c", work / "user/b_mm.c")
        for name in args.cases:
            with (logs / f"{name}-build.log").open("w") as out:
                build = subprocess.run(["make", "-j4", f"build-{name}"], cwd=work, stdout=out, stderr=subprocess.STDOUT, timeout=120)
            ok = False
            reason = "build failed"
            started = time.monotonic()
            if build.returncode == 0:
                log = logs / f"{name}-qemu.log"
                with log.open("w") as out:
                    proc = subprocess.Popen(["qemu-system-riscv64", "-machine", "virt", "-m", "128M", "-nographic", "-bios", "default", "-kernel", "bin/ucore.img", "-monitor", "none"], cwd=work, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
                    try:
                        reason = "timeout"
                        while time.monotonic() - started < 30:
                            text = log.read_text(errors="replace")
                            if "panic at" in text:
                                reason = "kernel/user panic"
                                break
                            if "init check memory pass." in text:
                                ok = CASES[name] in text
                                reason = "pass" if ok else "missing user completion marker"
                                break
                            if proc.poll() is not None:
                                reason = "QEMU exited before completion"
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
            results.append({"case": name, "pass": ok, "reason": reason, "seconds": round(time.monotonic() - started, 2)})
            print(f"{name}: {reason}", flush=True)
    (logs / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    return 0 if all(x["pass"] for x in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
