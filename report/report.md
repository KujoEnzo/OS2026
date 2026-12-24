# Lab 6 实验报告 · 进程调度

实验先将调度时机和进程生命周期接入统一框架，再分别用 RR 和 Stride 选择进程。两种策略共用时钟中断、调度入口、PCB 与上下文切换路径。用相同的 `priority` 负载比较等份轮转和按优先级分配的差异。

| 分工 | 当前材料 | 验证状态 |
| --- | --- | --- |
| 郝煦享 2412695 · 模块一、二 | [框架分析、流程图、RR 与测试](a-report.md) · [提示词](prompt.md) | [原版 RR 用例](logs/lab6-a/rr-check.log)通过，[五个子进程](logs/lab6-a/priority.log)的循环计数比约为 1∶1∶1∶1∶1。 |
| 田茂炜 2412784 · 模块三 | [Stride、比例推导与实测](b-report.md) · [提示词](b-prompt.md) | [15,000 次调度](logs/lab6-b/stride-check.log)的次数比为 1∶2∶3∶4∶5。两次 20 秒对照也得到相同整数比。 |

## 联合验收

默认调度器为 Stride。[课程脚本本地得分 60/60](logs/lab6-b/grade-final.log)，包括 RR 10 分、Stride 10 分、用户程序 30 分、启动检查 10 分。A 报告中的链接失败发生在仅完成 RR 的阶段。

评分脚本没有核对 CPU 分配比例。原版 2 秒 Stride 测试的三次整数比为 `1 2 2 3 3`、`1 2 2 3 3`、`1 2 2 3 4`。延长到 20 秒后，第一次测量的循环份额为 6.90%、13.51%、20.05%、26.55%、33.00%，与理论值相差不超过 0.34 个百分点。原始计数、误差来源和复现命令见 [B 报告](b-report.md)。两个 Challenge 未纳入本次实现。

[小组分工与接口约定](division.md) · [课程任务](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html) · [实验报告要求](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_5_labs_requirement.html)
