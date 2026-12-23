# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6: 进程调度 |
| **小组成员** | 2413157-张书晗、2412888-刚栋冰、2411514-蒲富坤 |
| **完成日期** | 2026-12-14 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2413157-张书晗 | 功能模块一（调度器框架准备）、功能模块二（RR） |
| 2412888-刚栋冰 | 功能模块三（Stride Scheduling 调度算法） |
| 2411514-蒲富坤 | Challenge 1（FIFO/SJF 调度算法）及实验报告 |

---

## 一、实验目的

<!-- 说明本次实验的主要目标和预期成果 -->

本实验的主要目的是：

1. 理解操作系统的调度管理机制；
2. 熟悉 ucore 的系统调度器框架，实现缺省的 Round-Robin（RR）调度算法；
3. 基于调度器框架实现 Stride Scheduling 调度算法来替换缺省的调度算法。

---

## 二、实验环境

你们使用的 AI 工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2413157-张书晗 | Claude Code（终端 Agent） | DeepSeek-V4 | 生成各模块代码与提示词 |
| 2411514-蒲富坤 | Claude Code（终端 Agent） | DeepSeek-V4 | 完成 Challenge 1（FIFO/SJF）及报告 |

**说明：**
- **AI 编程工具**：指具体使用的终端工具、编辑器插件、桌面应用或浏览器界面
- **底层模型**：指该工具使用的大语言模型及版本

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

本章围绕**处理器调度**这一核心主题展开，要解决的问题是：lab5 里进程只能按写死的 FIFO 顺序运行，无法满足「公平轮转」「按优先级分配 CPU」等多样化需求。为此，实验把调度部分改造成「**通用调度框架 + 可插拔调度类**」：`sched.c` 只保留进程入队/出队/切换的通用流程，具体算法抽到独立的 `default_sched.c`（RR）和 `default_sched_stride.c`（Stride）里，通过 `struct sched_class` 的函数指针接入框架。

### 2.2 功能的逐步实现

1. 首先实现**功能模块一：调度器框架准备** → 因为必须先搭好「调度类接口 + 运行队列 + 时钟节拍传递」这套框架，后续算法才能以插件形式接入；同时更新 `alloc_proc`（初始化调度字段）和 `interrupt_handler`（时钟中断交给 `sched_class_proc_tick`）。
2. 接着实现**功能模块二：Round Robin** → RR 是最简单、最典型的时间片轮转算法，用来跑通框架、验证入队/出队/选进程/节拍这条链路。
3. 然后实现**功能模块三：Stride Scheduling** → 在框架之上用「优先级 + 斜堆」实现按比例分配 CPU，并在 `sched_init` 里切换到 Stride。
4. 最后完成 **Challenge 1（FIFO/SJF）** → 借助框架的可扩展性，额外实现非抢占的 FIFO 和 SJF，并定量对比不同算法的等待/周转时间。

---

## 四、实验内容与实现

<!-- 
说明：本部分按照 exercises 文档中的练习顺序组织
每个功能模块或者练习中可能包含多项任务，请根据实际情况调整
-->

### 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2413157-张书晗

#### 模块功能描述

**需要实现/修改的函数：**

```c
static struct proc_struct *alloc_proc(void);          // kern/process/proc.c
void interrupt_handler(struct trapframe *tf);         // kern/trap/trap.c
```

**功能说明：**

- 本模块把 Lab6 新增的调度字段与统一调度框架接上：新建进程时初始化 `rq` / `run_link` / `time_slice` / `lab6_run_pool` / `lab6_stride` / `lab6_priority`，保证后续入队、出队、选进程不会碰到未定义节点或参数。
- 时钟中断不再在 `interrupt_handler` 里写死“每 100 次置 `need_resched`”，而是每个节拍调用 `sched_class_proc_tick(current)`，由当前调度类（RR 或 Stride）决定如何消耗时间片。
- 与其他模块的关系：为功能模块二、三提供合法 PCB 初值与节拍驱动；不实现具体调度算法。

#### 最终提示词

任务一（`alloc_proc`）最终提示词：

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

任务二（`interrupt_handler`）最终提示词：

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

#### 实现迭代过程

本模块的实现经历了 **2** 次主要迭代（含环境迁入），过程如下：

---

##### 第一次迭代

**遇到的问题：**
- 问题1：仅在 lab6 骨架上补调度字段时，链接失败：`undefined reference to default_sched_class`（RR 尚未实现），且前序 lab2–lab5 标记处仍为空，无法单独验证时钟节拍路径。
- 问题2：迁入 lab5 的 `interrupt_handler` 后仍使用 `++ticks % TICK_NUM == 0` 直接置 `need_resched`，与 Lab6“节拍交给调度类”的规格不符。

**问题解决策略：**
- 针对问题1：先按指导书要求把 lab2–lab5 代码填回标记处，并在 `alloc_proc` 中按提示词补齐 lab6 字段；RR/Stride 留给后续模块。
- 针对问题2：按任务二提示词改写 `IRQ_S_TIMER`：`clock_set_next_event()` → `ticks++` → `current != NULL` 时调用 `sched_class_proc_tick(current)`，其它中断分支保持不变。

---

##### 第二次迭代

**最终结果：**

经过 2 次迭代，该模块最终：
- ✅ 编译通过
- ✅ 与 RR/Stride 联调后 `make grade` 全部通过（含注入的调度类单元测试）
- ✅ `alloc_proc` 不再把未初始化节点交给调度器；时钟节拍由调度类处理

**关键改进点总结：**
1. 在 `[SPECIFICATION]` 中明确“不能提前入队”，避免 AI 在初始化时误调 `enqueue`。
2. 在时钟中断规格中强调“只转交节拍、不写死算法”，保证切换 Stride 时无需再改 `trap.c`。
3. 前序实验迁入时保留 `/* ==================== 开始改代码 ==================== */` 标记，便于复查。

---

### 功能模块二：Round Robin 调度算法

**负责人：** 2413157-张书晗

#### 模块功能描述

**需要实现/修改的函数：**

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class default_sched_class;
```

**功能说明：**

- 实现时间片轮转：可运行进程挂在 `run_list` 循环链表上，队尾入队、队首出队；时钟节拍消耗 `time_slice`，耗尽置 `need_resched`。
- 通过 `default_sched_class` 接入 `sched_init` / `wakeup_proc` / `schedule` 统一框架。
- 注入测试要求：`name == "RR_scheduler"`，且 `init` 后 `max_time_slice == MAX_TIME_SLICE`（测试在 `memset` 后直接调 `init`）。

#### 最终提示词

````markdown
[PROMPT]
**任务**：修改 `kern/schedule/default_sched.c`（如声明需要则同步修改 `default_sched.h`），在 `//lab6 function2 YOUR CODE` 标记位置生成完整的时间片轮转（Round Robin）调度模块，并通过 `default_sched_class` 接入统一调度框架。

本模块负责：运行队列初始化、可运行进程入队与出队、选择下一进程，以及时钟节拍到来后的时间片更新与重新调度标记。RR 为每个可运行进程提供较为均等的 CPU 机会：进程按运行队列顺序轮转；时间片耗尽后若仍可运行，应回到队尾等待下一轮。

本模块不负责：改写通用调度流程 `sched_init`/`wakeup_proc`/`schedule` 的框架逻辑（可依赖它们调用本模块接口）；不负责实现 Stride；不负责修改进程创建/销毁主流程（除正确维护本模块所需的 `rq`/`run_link`/`time_slice`/`need_resched` 状态外）。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在 Lab 6 指定标记位置补全。
- 使用框架提供的链表、进程转换宏与断言等机制；修改队列时 `run_link`、`rq`、`proc_num` 必须保持一致。
- 不得引入与 RR 调度无关的功能。
- 最终代码应能正常编译，并可通过 `make grade` 相关测试。

**输出要求**：
- 直接进行文件操作。
- 使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中的信息；宏名、字段名、函数签名以工程真实代码为准。

[RELY]
// 调度类接口（sched.h，字段与签名以工程为准）
struct sched_class {
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

// 运行队列（RR 使用链表组织可运行进程）
struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool; // RR 可不依赖该字段组织队列
};

// 进程控制块中 RR 相关字段
struct proc_struct {
    volatile bool need_resched;
    struct run_queue *rq;
    list_entry_t run_link;
    int time_slice;
    // ... 其他字段 ...
};

// 可用接口
void list_init(list_entry_t *elm);
void list_add_before(list_entry_t *listelm, list_entry_t *elm);
void list_del_init(list_entry_t *listelm);
list_entry_t *list_next(list_entry_t *listelm);
bool list_empty(list_entry_t *list);
#define le2proc(le, member) to_struct((le), struct proc_struct, member)
#define assert(x) ...

// 对外连接点：框架通过 default_sched_class 调用本模块
extern struct sched_class default_sched_class;

[GUARANTEE]
必须实现的主要接口：
```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);

struct sched_class default_sched_class; // 将上述接口接入统一调度框架
```

你可以根据需要添加：
- static 辅助函数（仅本模块内部使用）
- 模块内部宏定义

不得改变 `struct sched_class` 的公开接口约定；不得在本模块中改写通用 `schedule()` 流程来硬编码 RR。

[SPECIFICATION]
## RR_init
**Pre-Condition**:
- `rq` 指向将由本调度类管理的运行队列对象。

**Post-Condition**:
- 运行队列处于空队列状态：可运行进程容器已就绪，进程数量为 0，可供后续入队使用。

## RR_enqueue
**Pre-Condition**:
- `rq` 与 `proc` 均有效；`proc` 处于将被纳入可运行集合的上下文（由框架在唤醒/重新入队时调用）。
- `rq->max_time_slice` 表示该运行队列允许的最大时间片。

**Post-Condition**:
- `proc` 已成为该运行队列中的可运行成员；`proc->rq` 指向该队列；队列进程数量与成员集合一致。
- 若入队时剩余时间片无效（例如非正），则其时间片被调整为不超过该队列最大时间片的合法值，保证后续 `proc_tick` 可以正确消耗。

  **Case 1（正常入队）**:
  - 触发条件：进程尚未作为该队列成员重复挂入。
  - 行为与最终状态：进程进入运行队列尾部等待调度；`run_link`/`rq`/`proc_num`/`time_slice` 状态一致。

  **Case 2（时间片无效）**:
  - 触发条件：入队时 `proc->time_slice` 不构成正的有效剩余时间片。
  - 行为与最终状态：时间片被纠正为合法初值（与 `rq->max_time_slice` 语义一致），然后进程处于可被正确轮转的状态。

**Requirements**:
- 禁止破坏链表结构；禁止出现“进程已在队列中但 `rq`/`proc_num` 不一致”的状态。
- 空闲进程等特殊进程若被框架送入本接口，也必须维持队列不变量，不得使后续 `pick_next` 崩溃。

## RR_dequeue
**Pre-Condition**:
- `proc` 当前属于 `rq` 所管理的可运行集合。

**Post-Condition**:
- `proc` 已从该运行队列移除；相关队列状态（节点、所属队列关系、进程数量）同步更新且一致。

  **Case 1（正常出队）**:
  - 触发条件：进程确实位于该运行队列中。
  - 行为与最终状态：队列不再包含该进程；后续 `pick_next` 不会再选到它，除非再次入队。

## RR_pick_next
**Pre-Condition**:
- `rq` 有效，且其中进程集合与 `proc_num` 一致。

**Post-Condition**:
- 返回值是“下一个应运行的进程”或空。

  **Case 1（队列非空）**:
  - 触发条件：运行队列中至少有一个可运行进程。
  - 行为与最终状态：返回队首进程（按 RR 轮转顺序的下一个进程），不在本函数中偷偷消耗其全部时间片。

  **Case 2（队列为空）**:
  - 触发条件：运行队列为空。
  - 行为与最终状态：返回 `NULL`。

## RR_proc_tick
**Pre-Condition**:
- 由时钟中断路径经调度框架转发而来；`proc` 为当前正在计时的进程（通常为 `current`）。

**Post-Condition**:
- 正确反映本次时钟节拍对时间片的消耗；当时间片耗尽时，进程被标记为需要重新调度。

  **Case 1（仍有剩余时间片）**:
  - 触发条件：节拍到来后时间片尚未耗尽。
  - 行为与最终状态：剩余时间片减少；不因本次节拍错误地强制重调度。

  **Case 2（时间片耗尽）**:
  - 触发条件：时间片在本次节拍后变为耗尽。
  - 行为与最终状态：设置 `need_resched`，使内核在合适返回路径调用 `schedule()`；若该进程仍可运行，后续应由框架再次入队到队尾，形成轮转。

  **Case 3（空闲或其他无需抢占语义的边界）**:
  - 触发条件：当前进程不适合按普通时间片消耗处理，或时间片状态异常。
  - 行为与最终状态：不得破坏运行队列与调度框架状态；不得因错误断言导致内核崩溃。

## default_sched_class
**Pre-Condition**:
- 上述 RR 接口已实现。

**Post-Condition**:
- `default_sched_class` 的 `name` 与五个函数指针完整对应 RR 的 init/enqueue/dequeue/pick_next/proc_tick，使 `sched_init()` 可将当前调度类指向本模块后，唤醒、主动让出与时钟中断均通过统一接口更新 RR 状态。

**Requirements**:
- 本模块必须能与“进程变为可运行 → 入队尾 → 从队首选出执行 → 时钟消耗时间片 → 耗尽后重调度 → 再入队尾”的完整循环兼容。
- `run_list`、`proc_num`、`proc->rq`、`time_slice`、`need_resched` 共同记录 RR 状态，任一步更新不完整都视为不满足规格。
````

#### 实现迭代过程

本模块的实现经历了 **2** 次迭代，过程如下：

---

##### 第一次迭代

**遇到的问题：**
- 问题1：若 `RR_init` 只清零 `proc_num`、初始化链表而不设置 `max_time_slice`，注入测试 `assert(test_rq.max_time_slice == MAX_TIME_SLICE)` 会失败（测试不会先走 `sched_init` 赋值）。
- 问题2：仅实现 RR 但未实现 Stride 时，链接仍缺 `stride_sched_class`（头文件声明了两个类）。

**问题解决策略：**
- 针对问题1：在提示词/实现中要求 `RR_init` 自行设置 `rq->max_time_slice = MAX_TIME_SLICE`；入队时对非法 `time_slice` 纠正为该上限。
- 针对问题2：同步完成功能模块三的 `stride_sched_class` 定义，保证链接通过。

---

##### 第二次迭代

**最终结果：**

经过 2 次迭代，该模块最终：
- ✅ 编译通过
- ✅ `[Test RR Scheduler] PASS`
- ✅ 与框架联调后进程可按时间片轮转

**关键改进点总结：**
1. `[RELY]`/`[SPECIFICATION]` 对齐注入测试对 `max_time_slice` 的要求。
2. 明确 `pick_next` 只选不出队，出队由框架 `dequeue` 完成，避免双重删除。
3. 使用 `list_add_before` 实现队尾入队，保持 `run_link` / `rq` / `proc_num` 一致。

---

### 功能模块三：Stride Scheduling 调度算法

**负责人：** 2412888-刚栋冰

#### 模块功能描述

**需要实现/修改的函数：**

```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class stride_sched_class;
```

**功能说明：**

- 用斜堆组织可运行进程，每次选择当前 `stride` 最小者，并执行 `stride += BIG_STRIDE / priority`（`priority==0` 按 1 处理）。
- 比较函数用有符号差值处理 `uint32_t` 溢出，保证次序与理论一致。
- `sched_init` 切换到 `stride_sched_class` 后，`priority` 用户程序中高优先级进程获得更多 CPU（实测 acc 随 priority 大致正比）。

#### 最终提示词

````markdown
[PROMPT]
**任务**：修改 `kern/schedule/default_sched_stride.c`（如声明/切换需要则同步修改相关头文件与 `kern/schedule/sched.c` 中的调度类选择），在 `//lab6 function3 YOUR CODE` 标记位置生成完整的 Stride Scheduling 调度模块，定义 `stride_sched_class` 并接入现有调度框架。

本模块负责：用斜堆（优先队列）组织可运行进程，按当前最小 `stride` 选择下一进程，并按优先级更新步长，使经过足够多时间片后各进程获得的 CPU 时间大致与优先级成正比；同时用时间片与 `need_resched` 与时钟中断协同完成抢占。

本模块不负责：改写通用调度框架的主流程语义；不负责实现 RR；不负责改写用户态 `priority.c` 测试程序（但生成结果应能配合该测试观察优先级比例）。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留现有代码；只在 Lab 6 指定标记位置补全 Stride 实现。
- 使用 `libs/skew_heap.h` 提供的斜堆接口组织 `lab6_run_pool`；保持 `lab6_run_pool`、`rq`、`proc_num` 状态一致。
- 必须正确处理无符号整数 `stride` 溢出比较、优先级为零、空运行队列、时间片耗尽等边界。
- 完成后除本模块实现外，还需在 `sched_init()` 中把当前调度类切换为 `stride_sched_class`，否则系统仍运行 RR。
- 最终应能编译运行，并结合 `priority.c` 观察不同优先级进程获得的 CPU 时间大致符合优先级比例。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准。

[RELY]
// 调度类与运行队列（sched.h，以工程为准）
struct sched_class {
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool; // 斜堆队头；空队列时为 NULL
};

struct proc_struct {
    volatile bool need_resched;
    struct run_queue *rq;
    list_entry_t run_link;
    int time_slice;
    skew_heap_entry_t lab6_run_pool;
    uint32_t lab6_stride;
    uint32_t lab6_priority;
};

// 斜堆接口（libs/skew_heap.h）
typedef struct skew_heap_entry skew_heap_entry_t;
typedef int(*compare_f)(void *a, void *b);
void skew_heap_init(skew_heap_entry_t *a);
skew_heap_entry_t *skew_heap_insert(skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);
skew_heap_entry_t *skew_heap_remove(skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);

#define le2proc(le, member) to_struct((le), struct proc_struct, member)
#define assert(x) ...

// Stride 相关：BIG_STRIDE 为预先定义的大常数；进程步长与优先级满足
// pass = BIG_STRIDE / priority（priority>0），被调度后 stride += pass
// stride 使用 uint32_t，比较时必须在溢出下仍能得到“理论最小 stride”

extern struct sched_class stride_sched_class;

[GUARANTEE]
必须实现的主要接口：
```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);

struct sched_class stride_sched_class; // 接入统一调度框架
```

另外必须保证：
- `sched_init()` 当前调度类可切换到 `stride_sched_class`（否则测试仍走 RR）。

你可以根据需要添加：
- static 辅助函数与模块内宏（例如 `BIG_STRIDE`）
- 仅本模块使用的静态变量

不得改变调度框架公开调用约定；通用框架应无须了解 Stride 内部实现细节。

[SPECIFICATION]
## proc_stride_comp_f
**Pre-Condition**:
- 参数指向斜堆节点，可通过工程约定的转换关系得到对应 `proc_struct`。
- 进程的 `lab6_stride` 为无符号 32 位，可能已发生回绕。

**Post-Condition**:
- 比较结果反映两个进程在 Stride 算法意义下的先后次序：当前理论 `stride` 更小的进程应排在更前。
- 当发生无符号溢出时，仍能依据“差值在机器整数可表示范围内”的性质得到与理论一致的大小关系，而不是直接用裸数值大小误判。

## stride_init
**Pre-Condition**:
- `rq` 指向将由 Stride 调度类管理的运行队列。

**Post-Condition**:
- 运行队列为空容器：斜堆为空（队头为空）、进程数量为 0；若同时维护链表头，也应处于可安全使用的空状态。

## stride_enqueue
**Pre-Condition**:
- `rq`、`proc` 有效；`proc` 即将成为可运行集合成员。
- `proc->lab6_priority` 可能为 0 或正值；`rq->max_time_slice` 给出单次连续运行时间片上限相关语义。

**Post-Condition**:
- 进程已进入运行队列的优先队列结构；`proc_num` 与队列成员一致；`proc->rq` 指向该队列。
- 新入队进程具备可参与比较的 `stride` 相关状态，以及合法的剩余时间片（无效时间片应被纠正到与 `max_time_slice` 一致的合法范围）。

  **Case 1（正常入队）**:
  - 触发条件：进程尚未位于该优先队列中。
  - 行为与最终状态：节点插入后，斜堆顺序由 `proc_stride_comp_f` 维护；队列计数正确。

  **Case 2（优先级为零）**:
  - 触发条件：`lab6_priority == 0`。
  - 行为与最终状态：后续计算步长/更新 `stride` 时不得触发除零或未定义行为；调度结果仍保持队列结构合法。可将“零优先级”按实验约定解释为不影响系统稳定性的安全优先级语义（例如按最低正优先级处理），但必须在实现中前后一致。

## stride_dequeue
**Pre-Condition**:
- `proc` 当前位于 `rq` 的优先队列中。

**Post-Condition**:
- 进程已从斜堆移除；`lab6_run_pool` 队头、`proc_num` 与成员集合保持一致。

## stride_pick_next
**Pre-Condition**:
- `rq` 的优先队列状态与 `proc_num` 一致。

**Post-Condition**:
- 返回当前 `stride` 最小的可运行进程，或在空队列时返回 `NULL`。
- 对被选中的进程，按其优先级更新 `stride`（增加与优先级相关的步长 `pass`），使得长期运行下调度次数与优先级成正比这一 Stride 性质得以维持。

  **Case 1（队列非空）**:
  - 触发条件：`rq->lab6_run_pool != NULL`（或等价的非空判定）。
  - 行为与最终状态：返回当前最小 `stride` 对应进程；该进程的 `lab6_stride` 已按 `pass = BIG_STRIDE / priority`（在 priority 合法时）完成累加；`BIG_STRIDE` 的取值必须保证任意两进程 `stride` 之差在无符号 32 位表示下仍可通过约定比较得到正确次序。

  **Case 2（队列为空）**:
  - 触发条件：运行队列为空。
  - 行为与最终状态：返回 `NULL`，不访问空斜堆节点。

## stride_proc_tick
**Pre-Condition**:
- 由时钟中断经调度框架转发；`proc` 为正在计时的当前进程。
- 一个进程最多可连续运行与 `rq->max_time_slice` 对应的时间片额度。

**Post-Condition**:
- 正确消耗时间片；时间片耗尽时设置 `need_resched`，以触发进程切换。

  **Case 1（时间片未用完）**:
  - 触发条件：仍有剩余时间片。
  - 行为与最终状态：剩余时间片减少；不错误强制切换。

  **Case 2（时间片用完）**:
  - 触发条件：时间片耗尽。
  - 行为与最终状态：设置重新调度标记；后续由框架完成出队/再入队等通用流程，本函数不硬编码切换目标进程。

## stride_sched_class 与框架切换
**Pre-Condition**:
- 上述接口已实现。

**Post-Condition**:
- `stride_sched_class` 向通用框架提供 init/enqueue/dequeue/pick_next/proc_tick 五项操作。
- `sched_init()` 选择 `stride_sched_class` 作为当前调度类后，唤醒、让出与时钟中断均走 Stride 策略；通用框架无须理解斜堆与 stride 更新细节。

**Requirements**:
- 必须保留真实语义：优先队列头、进程斜堆节点、`stride`/`priority`/`time_slice`/`need_resched`、溢出安全比较、优先级与步长关系。
- 禁止用“每次全表扫描找最小 stride”替代斜堆实现作为最终交付（练习与手册要求使用优先队列实现）。
- 可通过编译与运行测试；结合 `priority.c`，不同优先级进程获得的 CPU 时间应大致符合优先级比例。
````

#### 实现迭代过程

本模块的实现经历了 **3** 次迭代，过程如下：

---

##### 第一次迭代

**遇到的问题：**
- 问题1：实现 Stride/RR 后内核仍无法启动：新版 QEMU 在开启 Sv39 后若无 `0x80000000` 恒等映射，OpenSBI 跳转到 `0x80200000` 后取指失败，串口只有 OpenSBI 横幅。
- 问题2：`make grade` 在 macOS 上解析 `-prog` 失败（BSD `expr substr` 不支持），进而把检查参数吃乱。

**问题解决策略：**
- 针对问题1：从已验证的 lab5 迁入 `kern/init/entry.S`（含恒等映射与高半区跳转），并统一 `qemu`/`grade.sh` 使用 `-kernel bin/ucore.img`。
- 针对问题2：按 lab5 经验把 `grade.sh` 改为 `select=${1#-}`，并加长超时、加固 gdb attach。

---

##### 第二次迭代

**遇到的问题：**
- 问题1：若运行时调度类仍为 RR，`priority` 程序无法体现优先级份额；指导书要求完成后切换到 `stride_sched_class`。

**问题解决策略：**
- 在 `sched_init` 中将 `sched_class` 指向 `stride_sched_class`；单元测试仍直接调用两个 `sched_class` 对象，不受影响。

---

##### 第三次迭代

**最终结果：**

经过 3 次迭代，该模块最终：
- ✅ 编译通过
- ✅ `[Test Stride Scheduler] PASS`
- ✅ `make grade` **Total Score: 60/60**
- ✅ `priority` 输出中 `child pid` 的 `acc` 随优先级升高而增大（例如 priority 5→5700000，priority 1→1928000），`sched result` 显示比例关系

**关键改进点总结：**
1. `[SPECIFICATION]` 明确溢出安全比较与 `priority==0` 防除零。
2. `BIG_STRIDE` 取 `0x7FFFFFFF`，满足手册对 32 位无符号 stride 差值上界的要求。
3. 环境侧补齐 `entry.S` 与 macOS `grade.sh`，否则算法正确也测不出来。

---

### Challenge 1：实现其他基本调度算法（FIFO、SJF）

**负责人：** 2411514-蒲富坤

#### 挑战要求

在 ucore 上实现尽可能多的各种基本调度算法（FIFO、SJF 等），设计测试用例，定量分析各算法在不同指标（等待时间、周转时间等）上的差异，并说明各算法的适用范围。

#### 实现概述

在 lab6 的「调度器框架 + 可插拔算法」基础上，新增两个非抢占调度类，并复用 `struct sched_class` 的五个接口接入框架：

| 文件 | 内容 |
|------|------|
| `kern/schedule/default_sched_fifo.c` | FIFO（先来先服务）：队尾入队、队首出队，`proc_tick` 不消耗时间片（非抢占） |
| `kern/schedule/default_sched_sjf.c` | SJF（最短作业优先）：`pick_next` 线性扫描选 `lab6_priority`（作业长度）最小的进程，非抢占 |
| `kern/schedule/sched.c` | `sched_init` 增加 `USE_SCHED_*` 宏选择机制（编译时切换算法） |
| `kern/process/proc.c` + `proc.h` | 新增 `lab6_set_priority_by_pid(pid, prio)`，让父进程能在 fork 后、子进程被调度前设置其作业长度 |
| `libs/unistd.h` + `kern/syscall/syscall.c` + `user/libs/*` | 新增 `SYS_lab6_set_priority_by_pid` 系统调用与用户态包装 |
| `user/sched_test.c` | 对比测试程序 |

**关键设计点：**

- SJF 复用 `proc->lab6_priority` 字段作为「作业长度」（CPU burst 的估计值），值越小作业越短。非抢占 SJF 必须在第一次选择前就知道各作业长度，所以新增 `lab6_set_priority_by_pid`，让父进程在 `fork()` 之后立刻把子进程的作业长度写入。
- 两个算法都是非抢占的：`proc_tick` 为空，进程一直运行到自行阻塞 / 退出 / `yield`，时钟中断不会强制换出。

#### 关键代码

`default_sched_sjf.c` 的核心（FIFO 与之对称，只是 `pick_next` 直接取队首）：

```c
static struct proc_struct *
sjf_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    if (le == &(rq->run_list))
        return NULL;                      // 空队列

    struct proc_struct *best = le2proc(le, run_link);
    while ((le = list_next(le)) != &(rq->run_list))
    {
        struct proc_struct *p = le2proc(le, run_link);
        if (p->lab6_priority < best->lab6_priority)
            best = p;                     // 作业长度更小者优先
    }
    return best;
}
```

`default_sched_fifo.c` 的 `fifo_proc_tick`（非抢占关键）：

```c
static void
fifo_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    /* 故意留空：不消耗时间片，时钟中断不抢占当前进程 */
}
```

`sched.c` 的切换机制：

```c
#if defined(USE_SCHED_FIFO)
    sched_class = &fifo_sched_class;
#elif defined(USE_SCHED_SJF)
    sched_class = &sjf_sched_class;
#elif defined(USE_SCHED_RR)
    sched_class = &default_sched_class;
#else
    sched_class = &stride_sched_class;   // 默认
#endif
```

#### 测试用例与结果

测试程序 `user/sched_test.c`：父进程 fork 出 5 个子进程，作业长度故意与 fork 顺序错开（fork 顺序 0..4，长度 {5,3,1,4,2}）；父进程用 `lab6_setpriority_by_pid` 设置各子进程作业长度后退出，剩下子进程由调度器依次选出，每个子进程打印自己的「开始时间戳」和「结束时间戳」。

**SJF 输出**（`images/sched_test_SJF.log`）：

```text
sched class: SJF_scheduler
job 2 start (len=1) at 0 ms     # 最短作业最先
job 4 start (len=2) at 10 ms
job 1 start (len=3) at 30 ms
job 3 start (len=4) at 60 ms
job 0 start (len=5) at 100 ms   # 最长作业最后
```

**FIFO 输出**（`images/sched_test_FIFO.log`）：

```text
sched class: FIFO_scheduler
job 0 start (len=5) at 0 ms     # 按 fork 顺序，不管作业长短
job 1 start (len=3) at 50 ms
job 2 start (len=1) at 70 ms
job 3 start (len=4) at 90 ms
job 4 start (len=2) at 130 ms
```

**结论**：SJF 的「开始顺序」是 2→4→1→3→0（按作业长度从小到大），FIFO 是 0→1→2→3→4（按到达顺序），两者清晰可辨。

#### 定量分析

以作业长度 {5,3,1,4,2}（单位：burst 时间）为已知参数，假设 5 个作业同时到达（父进程 fork 完即到达），计算各算法的平均等待时间与平均周转时间：

| 算法 | 完成顺序（作业长度） | 各作业等待时间 | 平均等待 | 各作业周转时间 | 平均周转 |
|------|---------------------|----------------|----------|----------------|----------|
| FIFO | 0(5),1(3),2(1),3(4),4(2) | 0,5,8,9,13 | **7.0** | 5,8,9,13,15 | **10.0** |
| SJF  | 2(1),4(2),1(3),3(4),0(5) | 0,1,3,6,10 | **4.0** | 1,3,6,10,15 | **7.0** |

SJF 相比 FIFO：平均等待时间降低 43%（7.0→4.0），平均周转时间降低 30%（10.0→7.0）。这与实测时间戳（SJF 各作业开始于 0/10/30/60/100ms，FIFO 开始于 0/50/70/90/130ms）一致。

**分析**：非抢占、作业长度已知的前提下，SJF 是最优的（能使平均等待/周转时间最小）；FIFO 会出现「队头效应」——最长的作业(5)挡在队首时，后面短作业全部干等，拉高平均等待。但 SJF 依赖作业长度可知，且可能让长作业长期饿死。

#### 各算法适用范围

| 算法 | 抢占 | 主要优点 | 主要缺点 | 适用场景 |
|------|------|----------|----------|----------|
| FIFO | 否 | 实现简单、按到达顺序公平、无饥饿 | 队头长作业阻塞短作业（护航效应），平均等待/周转差 | 批处理、无优先级差异 |
| SJF | 否 | 已知作业长度时平均等待/周转最优 | 长作业可能饿死，依赖作业长度可知 | 批处理、作业长度可预测 |
| RR | 是 | 响应时间快、进程间公平 | 平均周转差（上下文切换多），时间片大小难调 | 分时/交互式系统 |
| Stride | 是 | 按优先级比例精确分配 CPU 份额 | 实现较复杂（斜堆 + 溢出处理） | 需要按优先级分配 CPU 的场合 |

#### 实现迭代过程

本 challenge 实现经历 1 次主要修正：最初 SJF 的测试让子进程在自己 `main` 里设置 `lab6_priority`，但非抢占 SJF 在父进程退出后的**第一次选择**发生在任何子进程运行之前，此时所有子进程作业长度仍是 0，SJF 无法区分长短作业、退化成 FIFO。解决方式：新增 `lab6_set_priority_by_pid`，由父进程在 `fork()` 后、调度前把作业长度写入子进程 PCB，保证 `pick_next` 第一次选择时就能比较作业长度。

最终结果：SJF / FIFO 均按预期调度（见上文日志），`make grade` 保持 **60/60** 不回归。

---

## 五、测试与验证

<!-- 根据该实验的具体情况，提供完整的测试运行截图，应包含：
- 编译及运行成功的输出（make qemu），可能有多个
- 测试通过的结果（make grade），只有一个
-->

本实验验证方式与结果如下：

1. **编译**：`make` 成功生成 `bin/kernel` / `bin/ucore.img`。
2. **运行（`make qemu` / 手动加载 `priority`）**：调度类打印为 `stride_scheduler`；`priority` 设置 5..1 优先级后各子进程 `acc` 大致随优先级上升；最后出现 `all user-mode processes have quit.` 与 `init check memory pass.`。完整串口摘录见 `images/qemu_priority.log`。
3. **评分（`make grade`）**：注入 RR/Stride 单元测试后得分 **60/60**，日志见 `images/make_grade.log`。

**测试截图：**

![测试结果截图](./images/test_result.png)

![make grade 结果](./images/make_grade.jpg)

![make qemu 结果](./images/make_qemu.jpg)

---

## 六、实验总结与收获

### 对操作系统的理解

1. **调度器框架与调度算法解耦**（对应 OS 原理「调度」）：用 `struct sched_class` 里的函数指针把「谁该被调度」与「具体怎么选」分开，类似面向对象的多态。OS 原理里的调度是抽象概念，本实验用 C 的函数指针表把它落实成可插拔的模块。
2. **RR 时间片轮转**（对应「分时调度」）：每个进程一个时间片，用完即置 `need_resched` 重新调度，体现公平与响应时间之间的权衡。
3. **Stride Scheduling 与优先级**（对应「按优先级分配 CPU」）：stride 每次累加 `BIG_STRIDE/priority`，选 stride 最小者，让 CPU 份额与优先级成正比；用有符号差值处理 32 位无符号溢出。
4. **调度指标**（对应「调度算法的评价」）：本实验 challenge 里比较了 FIFO/SJF 的等待时间、周转时间，体会不同算法在不同指标下的优劣。

OS 原理中很重要但本实验没有完全对应上的：多核/多队列调度（负载均衡）、实时调度（EDF/RMS 的硬实时保证）、CFS 的虚拟运行时间 vruntime 等（CFS 在 challenge 2 中作为选做）。

### AI 协作开发的经验

1. 把需求写成带 `[RELY]/[GUARANTEE]/[SPECIFICATION]` 的提示词，比直接说「帮我实现 XX」更能让 AI 一次生成接近正确的代码。
2. AI 生成的代码经常在「边界情况」上出错（空队列、时间片为 0、引用计数），需要在提示词里显式列出这些约束，并用测试用例验证。
3. 环境问题（工具链、QEMU 版本、链接脚本）往往比算法本身更容易卡住，调试时要先排除环境因素。

---
