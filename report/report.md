# Lab5 实验报告：用户程序与进程生命周期

基于小组仓库 lab5 提交 `f6129d1dcf81f64f2be0ac6d36afa4b4b5fb16b1`，本地分支为 `codex/lab5-b-process`。

| 成员 | 实现与报告 | 验证 |
| --- | --- | --- |
| A（2412695） | Lab3 回填、用户态系统调用、首个用户 ELF 装载与启动 | 原报告包含双 GDB、hello、testbss、pgdir 和 exec 探针 |
| B（田茂炜，2412784） | Lab2/Lab4 回填、fork/地址空间复制、exit/wait/yield/kill | 完整评分 130/130，十一项独立测试和分配器专项通过 |

- [A 原报告与双 GDB 记录](a-report.md)
- [B 实现规格、问题分析、测试与复现](b-report.md)
- [真实提示词记录](prompt.md)
- [完整评分日志](logs/lab5-b/grade.log)
- [独立测试结果](logs/lab5-b/results.json)

评分使用 `-kernel` 装载参数和 GDB 等待适配器。官方判分脚本、注入器和测试断言保持原样；除零用户程序显式执行 RISC-V `divw`，避免 C 未定义行为影响课程预期。详细条件见 B 报告。交付保留原始文本日志，没有将日志排版图冒充终端截图。
