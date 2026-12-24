"""Boot the course RR test and extra cases in a disposable kernel. No grade edits."""
from pathlib import Path
import shutil
import subprocess
import tempfile

source = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="lab6-rr-") as tmp:
    root = Path(tmp) / "code"
    shutil.copytree(source, root, ignore=shutil.ignore_patterns("bin", "obj", ".git"))
    # The submitted kernel boots Stride. Select RR only in this test copy.
    sched = root / "kern/schedule/sched.c"
    sched.write_text(sched.read_text().replace("sched_class = &stride_sched_class;",
                                               "sched_class = &default_sched_class;"))
    for name in ("test_lab6.c", "rr_cases.c"):
        shutil.copy(root / "tools" / name, root / "kern/schedule" / name)
    init = root / "kern/init/init.c"
    text = init.read_text()
    assert text.count("    proc_init();") == 1
    init.write_text(text.replace("    proc_init();",
                                 "    proc_init();\n    extern void check_rr(void);\n    check_rr();"))
    subprocess.run(["make", "-j4", "build-spin"], cwd=root, check=True)
    cmd = ["qemu-system-riscv64", "-machine", "virt", "-nographic",
           "-bios", "default", "-kernel", "bin/ucore.img", "-no-reboot"]
    run = subprocess.run(cmd, cwd=root, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, timeout=15, check=True)
    log = run.stdout.decode(errors="replace")
    print(log, end="")
    for expected in ("sched class: RR_scheduler", "[Test RR Scheduler] PASS",
                     "[RR] PCB, FIFO, remaining slice, expiry and empty queue passed.",
                     "I am the child. spinning", "spin may pass.", "init check memory pass."):
        if expected not in log:
            raise SystemExit("Missing: " + expected)
    if "panic" in log:
        raise SystemExit("Unexpected panic")
