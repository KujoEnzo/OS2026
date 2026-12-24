# OS2026 · Lab 6 进程调度

**课程脚本本地评分 [60/60](report/logs/lab6-b/grade-final.log)**。郝煦享（2412695）完成公共回填、调度框架和 RR，田茂炜（2412784）完成 Stride、比例验证及联合测试。默认启动 Stride，保留 RR 调度类。

- [实验报告](report/report.md) · [分工](report/division.md) · [A 的框架和 RR](report/a-report.md) · [B 的 Stride 和对比实验](report/b-report.md)
- [RR 检查](report/logs/lab6-b/rr-check.log) · [GDB 轮转记录](report/logs/lab6-a/trace-gdb.log) · [Stride 调度次数](report/logs/lab6-b/stride-check.log) · [20 秒实验](report/logs/lab6-b/priority-20000.log)

## 在 WSL 复现

从本分支根目录执行，需 GNU Make、RISC-V 交叉工具链、QEMU 和 Python 3。

```sh
cd code
make clean
make -j4 build-priority
make qemu
python3 tools/check_rr.py
python3 tools/check_stride.py
python3 tools/check_stride.py --long
make grade GDB=gdb-multiarch 'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
```

默认程序为 `priority`。原版 2 秒测试的整数比有启动偏差。两次 20 秒实验均得到 `1 2 3 4 5`。独立检查脚本只在临时副本中切换 RR、注入用例或延长测量时间。评分使用原版测试和程序，需安装 gdb-multiarch 和 bc。两个 Challenge 未实现。
