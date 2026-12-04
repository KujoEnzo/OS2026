# OS2026 · Lab5 用户程序

本地 lab5 分支包含课程骨架和 A 组员（2412695）的实现。A 负责用户态系统调用和第一个用户程序的启动，模块二的 `do_wait` 与模块三、四由 B 负责。

- [A 部分实验报告与双 GDB 记录](report/report.md)
- [提示词及任务细化](report/prompt.md)
- [验证原始日志](report/logs/lab5-a/)

`code/` 对应课程的 `labcodes/lab5`。A 的目标文件已编译。结合前序代码和临时进程测试依赖后，`hello`、`testbss`、`pgdir` 及用户态 `exec` 探针均已通过。完整课程评分依赖 B 的回填和进程管理实现。
