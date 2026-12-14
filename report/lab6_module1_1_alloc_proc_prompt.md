# Lab6 功能模块一 · 任务一提示词：更新进程控制块调度字段初始化

依据实验指导书（在线版，非本地笔记）：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块一 · 任务一](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html)
- [调度算法框架](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_3_schedule.html)
- [项目组成](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_2_structure.html)

````markdown
[PROMPT]
**任务**：修改 `kern/process/proc.c`，在已补回前序实验（lab2/lab3/lab4/lab5）`alloc_proc` 初始化逻辑的基础上，完成 Lab 6 对进程控制块调度相关字段的初始化更新，使新建进程在进入调度框架前具有确定、安全的初始调度状态。

本任务只负责：为 Lab 6 新增/扩展的调度字段建立合法初值，避免调度器入队、出队、选进程时使用未定义的链表节点、斜堆节点或未初始化的调度参数。

本任务不负责：实现 RR/Stride 调度算法本体；不负责把新建进程加入运行队列；不负责改写 `struct proc_struct` 字段定义；不负责修改 `wakeup_proc`/`schedule` 等调度框架代码。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留 `alloc_proc` 中前序实验对其他字段的初始化，不得删除或改写其既有语义。
- 只在标记为 `//lab6 function1-1 YOUR CODE update alloc_proc` 的位置补全 Lab 6 更新。
- 调度字段名、类型必须与工程中 `struct proc_struct` 实际定义一致。
- 初始化逻辑不能提前把进程加入任何运行队列。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准；字段名与宏名不得凭记忆改写。

[RELY]
// Lab6 进程控制块中与调度相关的字段（字段名以工程 proc.h 为准）
struct proc_struct {
    // ... 前序实验已有字段保持不变 ...
    volatile bool need_resched;
    struct run_queue *rq;              // 所属运行队列指针
    list_entry_t run_link;             // RR 等链表调度使用的队列节点
    int time_slice;                    // 剩余时间片
    skew_heap_entry_t lab6_run_pool;   // Stride 优先队列节点
    uint32_t lab6_stride;              // 当前 stride
    uint32_t lab6_priority;            // 优先级
};

// 可用初始化接口（以工程真实声明为准）
void *kmalloc(size_t size);
void *memset(void *s, char c, size_t n);
void list_init(list_entry_t *elm);
void skew_heap_init(skew_heap_entry_t *a);

[GUARANTEE]
必须修改的接口：
```c
static struct proc_struct *alloc_proc(void);  // kern/process/proc.c
```

修改目标：在保留前序实验初始化的前提下，为调度相关字段给出确定初值。

你可以根据需要添加：
- 本函数内部的局部辅助逻辑（不得改变公开接口）

不得：
- 删除/改写前序实验已完成的字段初始化
- 在 `alloc_proc` 中调用调度类 `enqueue` 或把进程挂入全局运行队列
- 修改其他文件来“绕过”本任务的初始化要求

[SPECIFICATION]
## alloc_proc
**Pre-Condition**:
- 内核堆可用；`kmalloc` 行为与现有工程一致。
- 前序实验所需的进程控制块字段初始化逻辑已经存在或可保留。
- Lab 6 工程中的 `struct proc_struct` 已包含 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority` 等调度字段。

**Post-Condition**:
- 若分配失败：返回 `NULL`，不留下半初始化对象。
- 若分配成功：返回的进程控制块中，前序字段语义不变；调度相关字段全部处于“未入队、可安全使用”的初始状态。

  **Case 1（分配失败）**:
  - 触发条件：无法为进程控制块分配内存。
  - 行为与最终状态：返回 `NULL`。

  **Case 2（分配成功）**:
  - 触发条件：成功获得一块 `proc_struct` 内存。
  - 行为与最终状态：
    - 保留前序实验对状态、pid、栈、地址空间、上下文、家族关系等字段的既有初始化语义；
    - `rq` 表示“尚未属于任何运行队列”；
    - `run_link` 与 `lab6_run_pool` 作为节点结构已完成初始化，内容确定，可被后续入队接口安全使用；
    - `time_slice`、`lab6_stride`、`lab6_priority` 具有确定初值，不会把未定义数值带入后续 RR/Stride 调度；
    - 进程此时仍未进入任何运行队列，也未被标记为因本初始化而需要调度。

**Requirements**:
- 调度字段初始化必须与 `struct proc_struct` 实际定义一一对应，禁止遗漏 Lab 6 练习要求的字段。
- 链表节点与斜堆节点不得保留未定义内容。
- 本函数只建立“进入调度框架前”的安全初值，不承担选择调度算法或维护运行队列一致性的职责。
````
