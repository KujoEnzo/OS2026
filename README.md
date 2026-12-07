# OS2026 · Lab5 用户程序

本地 `codex/lab5-b-process` 基于小组 lab5 的 A 实现，已完成 B 的模块三、模块四、`do_wait` 和 Lab2/Lab4 回填。完整评分在报告所列适配参数下为 **130/130**，十一项独立测试与分配器专项通过。

- [完整报告入口](report/report.md)
- [A：用户态入口、ELF 装载与双 GDB](report/a-report.md)
- [B：进程管理、复现命令与验证](report/b-report.md)
- [提示词记录](report/prompt.md)
- [B 原始日志](report/logs/lab5-b/)

`code/` 对应课程 labcodes/lab5。在 Linux/WSL 中进入 code，执行：

```sh
make -j4
python3 tools/b_tests/run.py
B_GRADE_LOGS="$PWD/../report/logs/lab5-b" make grade \
  'GDB=python3 tools/b_tests/grade_gdb.py' \
  'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
```

官方判分规则未修改。工具链兼容修复、评分等待适配器及除零用例调整见 B 报告。A 原始报告和日志已保留，代码通过 codex/lab5-b-process 分支向小组 lab5 发起 PR。
