"""Run the Stride checks or a longer priority observation in a disposable tree."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--long", action="store_true", help="extend only MAX_TIME to 20000 ms")
args = parser.parse_args()
source = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="lab6-stride-") as tmp:
    root = Path(tmp) / "code"
    shutil.copytree(source, root, ignore=shutil.ignore_patterns("bin", "obj", ".git"))
    expected = ["sched class: stride_scheduler", "init check memory pass."]
    if args.long:
        program = root / "user/priority.c"
        text = program.read_text()
        assert text.count("#define MAX_TIME  2000\n") == 1
        program.write_text(text.replace("#define MAX_TIME  2000\n", "#define MAX_TIME  20000\n"))
        expected.append("sched result:")
    else:
        for name in ("test_lab6.c", "stride_cases.c"):
            shutil.copy(root / "tools" / name, root / "kern/schedule" / name)
        init = root / "kern/init/init.c"
        text = init.read_text()
        assert text.count("    proc_init();") == 1
        init.write_text(text.replace("    proc_init();",
                                     "    proc_init();\n    extern void check_stride(void);\n    check_stride();"))
        expected.extend(["[Test Stride Scheduler] PASS", "[Stride] heap, wraparound",
                         "[Stride] dispatches: 1000 2000 3000 4000 5000"])
    subprocess.run(["make", "-j4", "build-priority"], cwd=root, check=True)
    cmd = ["qemu-system-riscv64", "-machine", "virt", "-nographic", "-bios", "default",
           "-kernel", "bin/ucore.img", "-no-reboot"]
    run = subprocess.run(cmd, cwd=root, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, timeout=90 if args.long else 20, check=True)
    log = run.stdout.decode(errors="replace")
    print(log, end="")
    for marker in expected:
        if marker not in log:
            raise SystemExit("Missing: " + marker)
    if "panic" in log:
        raise SystemExit("Unexpected panic")
