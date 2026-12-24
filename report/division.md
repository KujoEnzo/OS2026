# Lab 6 双人分工

**联合验收已完成。** [B 的报告](b-report.md)和[最终评分 60/60](logs/lab6-b/grade-final.log)记录合并结果。以下保留开发阶段分工与交接约定。当前默认运行 Stride，复现 RR 请用 `python3 tools/check_rr.py` 在临时副本中运行。

以[课程练习](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html)和[报告要求](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_5_labs_requirement.html)为准，沿用[小组 Lab 5](https://github.com/KujoEnzo/OS2026/tree/lab5) 的 A、B 身份。小组提交分支为 `lab6`，`code/` 对应课程的 `labcodes/lab6/`。下表路径以 `code/` 为起点。

| 责任人 | 代码范围 | 独立验收与报告 |
| --- | --- | --- |
| A 郝煦享 2412695 | 从 Lab 5 已合并版本迁移 Lab 2–5 依赖。模块一更新 `kern/process/proc.c` 的 `alloc_proc`、`kern/trap/trap.c` 的时钟中断，补齐 `kern/schedule/sched.c` 的通用 `schedule`。模块二在 `kern/schedule/default_sched.c` 实现 RR 的五个接口和 `default_sched_class`。 | 先以 RR 启动。验证队列、时间片、抢占、进程回收，保存原版 RR 用例、QEMU 和阶段评分日志。写框架六问、流程图、Lab 5 对照、RR 分析和提示词。 |
| B 田茂炜 2412784 | 模块三在 `kern/schedule/default_sched_stride.c` 编写比较器和五个 Stride 接口，导出 `stride_sched_class`。负责斜堆、优先级为零、无符号回绕、时间片及出入队一致性。联调时只改 `sched_init` 的策略选择。 | 验证空堆、单节点、多进程、回绕与零优先级。切换后跑 `priority.c` 和完整 `make grade`，保留原始输出。写 Stride 规格、提示词、生成代码核对、比例推导及实测偏差。 |

## 并行开发与交接

1. A 交付默认运行 RR 的公共代码。B 可先对照官方头文件写 Stride，拿到 A 版本后从 `lab6` 建个人开发分支，只移入策略文件。两人各自将负责的 Lab 6 注释里的 `YOUR CODE` 替换为本人学号。
2. 两个调度类的 name 字段分别为 `RR_scheduler` 和 `stride_scheduler`。运行中进程不留在等待队列。新 PCB 的队列指针为空，链表节点自环，堆节点无父子，时间片和 stride 为 0，初始优先级为 1。空队列选择返回 `NULL`。选中进程后由通用框架调用 `dequeue`，策略不得提前摘除。idle 由框架单独处理。
3. B 先在 RR 模式保留 A 的对照结果，再把 `sched_class = &default_sched_class` 改为指向 `stride_sched_class`。运行 `make build-priority` 并用 QEMU 核对策略名、五个子进程计数及回收结果。RR 应接近等份，Stride 的长期份额应接近 1∶2∶3∶4∶5。评分脚本未检查这一比例，需单独分析。
4. 完整评分会同时引用两个类。B 合并后记录两项调度器检查、用户程序和启动检查，满分为 60。本机的兼容命令见下文，合并后需实测并保留日志。双方共同复核 `report/report.md` 的链接、学号及实际结果，B 补充 `report/b-report.md`、B 的提示词与日志。最后由小组提交远端。
5. Challenge 1 的其他策略及定量对照另行安排。Challenge 2 的 CFS 为自选且不计分。两项均未纳入本次 A 的必做范围。

## 复现和合并检查

在 A 版本的 `code/` 中运行以下命令，使用默认的 RR 调度器。

```sh
make clean && make -j4 && make qemu
python3 tools/check_rr.py
```

A 已测得 `sched result: 1 1 1 1 1`，原版 RR 测试通过。A 版本单独运行完整评分时缺少 `stride_sched_class`，尚无总分。B 接入后在 `code/` 中执行以下命令，保存调度类名称、子进程输出、回收检查和最终分数。最后一条给课程评分脚本补上本机 OpenSBI 所需的内核启动参数。

```sh
make clean && make -j4 build-priority && make qemu
make grade GDB=gdb-multiarch 'QEMU=qemu-system-riscv64 -kernel bin/ucore.img'
```
