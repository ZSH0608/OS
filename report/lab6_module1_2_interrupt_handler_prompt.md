# Lab6 功能模块一 · 任务二提示词：更新时钟中断处理以接入调度框架

依据实验指导书（在线版，非本地笔记）：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块一 · 任务二](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html)
- [调度算法框架](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_3_schedule.html)
- [RR调度算法实现](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_4_RR.html)

````markdown
[PROMPT]
**任务**：修改 `kern/trap/trap.c`，在保留实验三中断处理框架的基础上，完成 Lab 6 对 `IRQ_S_TIMER` 时钟中断分支的更新，使每一次时钟节拍能够持续触发，并把节拍交给当前调度类处理，从而驱动 RR 或 Stride 更新时间片与 `need_resched`。

本任务只负责：时钟中断路径与统一调度框架 `sched_class_proc_tick` 的衔接。

本任务不负责：实现任何具体调度算法（不得在中断处理函数中写死 RR 或 Stride）；不负责改写其他中断原因分支；不负责实现 `schedule()`/`wakeup_proc()` 本体。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在标记为 `//lab6 function1-2 YOUR CODE update interrupt_handler` 的位置完成 Lab 6 更新。
- 不得删除其他中断原因的处理逻辑。
- 不得在 `interrupt_handler` 中直接实现某一种调度算法的入队/出队/选进程逻辑。
- 时钟事件必须能够持续触发。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准。

[RELY]
// 中断与时钟相关（名称以工程为准）
#define IRQ_S_TIMER ...
extern volatile size_t ticks;
extern struct proc_struct *current;
struct trapframe;

void clock_set_next_event(void);

// 调度框架提供的统一节拍接口（名称以工程 sched 模块为准）
// 作用：把当前时钟节拍交给当前调度类的 proc_tick，由具体调度策略决定如何更新时间片与 need_resched
void sched_class_proc_tick(struct proc_struct *proc);

[GUARANTEE]
必须修改的接口：
```c
void interrupt_handler(struct trapframe *tf);  // kern/trap/trap.c
```

修改目标：`IRQ_S_TIMER` 分支重新设置下一次时钟事件、更新时钟计数，并在 `current` 有效时调用 `sched_class_proc_tick(current)`。

你可以根据需要添加：
- 仅服务于本分支可读性的局部变量

不得：
- 删除/破坏非时钟中断分支
- 在本函数中直接写死 RR/Stride 的队列操作或选进程逻辑
- 取消下一次时钟事件的设置，导致时钟中断停止

[SPECIFICATION]
## interrupt_handler
**Pre-Condition**:
- `tf` 指向本次中断保存的合法 trapframe；`tf->cause` 可区分中断类型。
- 调度框架已提供可调用的统一节拍接口；具体调度类（RR 或 Stride）由框架当前配置决定。
- 实验三及前序实验对非时钟中断的处理逻辑应继续有效。

**Post-Condition**:
- 非 `IRQ_S_TIMER` 路径保持原有语义，不被本更新破坏。
- 对 `IRQ_S_TIMER`：下一次时钟事件已重新设置；时钟计数已反映本次节拍；若存在有效的当前进程，则本次节拍已交给当前调度类处理。

  **Case 1（非 S 态时钟中断）**:
  - 触发条件：中断原因不是 `IRQ_S_TIMER`。
  - 行为与最终状态：保持原有处理逻辑，不把节拍误交给调度框架。

  **Case 2（S 态时钟中断，且 current 有效）**:
  - 触发条件：中断原因为 `IRQ_S_TIMER`，且 `current != NULL`。
  - 行为与最终状态：重新设置下一次时钟事件；更新时钟计数；调用统一节拍接口，把 `current` 交给当前调度类的 `proc_tick`。是否设置 `need_resched`、如何消耗时间片，由当前调度类决定，而不是由本函数硬编码。

  **Case 3（S 态时钟中断，但 current 无效）**:
  - 触发条件：中断原因为 `IRQ_S_TIMER`，但当前没有有效进程（`current == NULL`）。
  - 行为与最终状态：仍必须保证时钟事件可持续触发，并正确更新时钟计数；不得对空的当前进程调用节拍接口。

**Requirements**:
- Lab 6 的 RR 与 Stride 都依赖时钟中断驱动时间片；本更新必须保证节拍能到达调度框架，否则进程无法及时触发重新调度。
- 中断处理函数只做“转交节拍”，不做“选择调度算法”。
- 不得依赖 lab5 中“每隔固定次数直接置 `need_resched`”的旧逻辑作为最终调度策略来源；时间片与重调度标记应由调度类 `proc_tick` 维护。
````
