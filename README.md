# OS2026 · Lab 6 进程调度

**当前为 A 的 RR 版本。** 郝煦享（2412695）完成公共回填、调度框架及 Round Robin。田茂炜（2412784）负责接入 Stride 并完成小组总评。课程 RR 测试已独立通过，当前版本尚无两种策略的合并评分。

- [分工与交接](report/division.md) · [报告入口](report/report.md) · [A 的实现与实验数据](report/a-report.md) · [提示词](report/prompt.md)
- [RR 用例](report/logs/lab6-a/rr-check.log) · [QEMU 等份调度](report/logs/lab6-a/priority.log) · [GDB 轮转记录](report/logs/lab6-a/trace-gdb.log) · [评分链接诊断](report/logs/lab6-a/grade-link.log)

## 在 WSL 复现 RR

从本分支根目录执行，需 GNU Make、RISC-V 交叉工具链、QEMU 和 Python 3。

```sh
cd code
make clean
make -j4
make qemu
python3 tools/check_rr.py
```

默认程序为 `priority`。看到 `sched class: RR_scheduler` 和 `init check memory pass.` 后，客户机自动关机。课程的 `make grade` 在一次构建中调用两个调度类，B 接入后再执行全量验收。命令和注意事项见[报告](report/a-report.md)。
