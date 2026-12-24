# 操作系统实验报告

## 目录

- [实验基本信息](#实验基本信息)
  - [小组分工](#小组分工)
- [一、实验目的](#一实验目的)
- [二、实验环境](#二实验环境)
- [三、实验整体逻辑分析](#三实验整体逻辑分析)
  - [2.1 本章节的逻辑主线](#21-本章节的逻辑主线)
  - [2.2 功能的逐步实现](#22-功能的逐步实现)
- [四、实验内容与实现](#四实验内容与实现)
  - [功能模块一：调度器框架准备、代码更新与理解](#功能模块一调度器框架准备代码更新与理解)
    - [模块功能描述](#模块功能描述)
    - [最终提示词](#最终提示词)
    - [实现迭代过程](#实现迭代过程)
  - [功能模块二：Round Robin 调度算法](#功能模块二round-robin-调度算法)
    - [模块功能描述](#模块功能描述-1)
    - [最终提示词](#最终提示词-1)
    - [实现迭代过程](#实现迭代过程-1)
    - [1. 比较 Lab5 和 Lab6 中都存在、但实现不同的函数](#1-比较-lab5-和-lab6-中都存在但实现不同的函数)
    - [2. 提示词生成的 RR 调度模块如何实现各项接口](#2-提示词生成的-rr-调度模块如何实现各项接口)
    - [3. `make grade` 结果，以及 QEMU 中观察到的调度现象](#3-make-grade-结果以及-qemu-中观察到的调度现象)
    - [4. Round Robin 的优缺点，以及时间片大小的影响](#4-round-robin-的优缺点以及时间片大小的影响)
    - [5. 拓展思考](#5-拓展思考)
  - [功能模块三：Stride Scheduling 调度算法](#功能模块三stride-scheduling-调度算法)
    - [模块功能描述](#模块功能描述-2)
    - [最终提示词](#最终提示词-2)
    - [实现迭代过程](#实现迭代过程-2)
    - [Stride 调度算法课后题](#stride-调度算法课后题)
  - [Challenge 1：实现其他基本调度算法（FIFO、SJF）](#challenge-1实现其他基本调度算法fifosjf)
    - [挑战要求](#挑战要求)
    - [实现概述](#实现概述)
    - [关键代码](#关键代码)
    - [测试用例与结果](#测试用例与结果)
    - [定量分析](#定量分析)
    - [各算法适用范围](#各算法适用范围)
    - [实现迭代过程](#实现迭代过程-3)
- [五、测试与验证](#五测试与验证)
- [六、实验总结与收获](#六实验总结与收获)
  - [对操作系统的理解](#对操作系统的理解)
  - [AI 协作开发的经验](#ai-协作开发的经验)

---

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
- 编译通过且与 RR/Stride 联调后 `make grade` 全部通过（含注入的调度类单元测试）
- `alloc_proc` 不再把未初始化节点交给调度器；时钟节拍由调度类处理

**关键改进点总结：**
1. 在 `[SPECIFICATION]` 中明确“不能提前入队”，避免 AI 在初始化时误调 `enqueue`。
2. 在时钟中断规格中强调“只转交节拍、不写死算法”，保证切换 Stride 时无需再改 `trap.c`。
3. 前序实验迁入时保留 `/* ==================== 开始改代码 ==================== */` 标记，便于复查。

---

下面按实验指导书任务三的 6 个问题讲解。依据是指导书的练习页、调度框架页，以及当前仓库里的 Lab6 代码；Lab5 的对照来自 `origin/lab5`。

当前代码和指导书有一处不同，先说明：指导书要求功能模块二完成后默认使用 RR 的 `default_sched_class`，功能模块三完成后改选 `stride_sched_class`。当前代码在 `sched_init` 里用编译宏选择算法，不传宏时默认使用 Stride。下面讲切换机制时会写清楚。

---

##### 1. 调度类结构体分析

###### 1.1 `struct sched_class` 是什么

`struct sched_class` 定义在 `kern/schedule/sched.h`。它不是某一个具体算法，而是一组调度接口的集合。每种调度算法都要实现同样的五个操作，再把这些函数的地址填进一个 `sched_class` 对象。

框架通过全局指针 `sched_class` 找到当前正在使用的算法。调用时写 `sched_class->enqueue(...)`，实际执行的是当前算法自己的入队函数。

###### 1.2 每个成员的作用和调用时机

```17:30:code/kern/schedule/sched.h
struct sched_class
{
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};
```

**`name`**  
调度类的名字字符串。`sched_init` 初始化完成后打印它。RR 的名字是 `"RR_scheduler"`，Stride 的名字是 `"stride_scheduler"`。它不参与选择进程。

**`init`**  
初始化运行队列。参数 `rq` 是要初始化的运行队列。  
调用时机：`sched_init` 选定当前调度类之后，执行 `sched_class->init(rq)`。  
RR 对应 `RR_init`，把链表初始化为空，并把进程数设为 0。Stride 对应 `stride_init`，把斜堆根指针设为 `NULL`，并把进程数设为 0。

**`enqueue`**  
把一个可运行进程放进运行队列。  
调用时机有两处：

- `wakeup_proc`：一个进程从睡眠变为可运行，并且它不是当前正在运行的进程时，调用 `sched_class_enqueue`，后者再调用 `sched_class->enqueue`。
- `schedule`：当前进程如果仍然可运行，先把它重新放回运行队列，再去选下一个进程。

RR 把进程接到链表尾部。Stride 把进程插入斜堆。两者都会在时间片无效时，把 `time_slice` 设为队列允许的最大时间片。

**`dequeue`**  
把一个进程从运行队列中取出。  
调用时机：`schedule` 选出下一个进程之后，调用 `sched_class_dequeue`，后者再调用 `sched_class->dequeue`。运行队列里保存的是正在等待 CPU 的进程。被选中运行的进程要离开队列。

**`pick_next`**  
从运行队列中选出下一个要运行的进程。队列为空时返回 `NULL`。  
调用时机：`schedule` 在当前进程重新入队之后，调用 `sched_class_pick_next`，后者再调用 `sched_class->pick_next`。  
这个函数只负责选出进程，不负责把它移出队列。移出队列由随后的 `dequeue` 完成。  
RR 返回链表队首进程。Stride 返回斜堆根节点对应的进程，并增加该进程的 `lab6_stride`。

**`proc_tick`**  
处理一次时钟节拍。  
调用时机：时钟中断进入 `interrupt_handler` 后，调用 `sched_class_proc_tick(current)`。如果当前进程不是空闲进程，该函数再调用 `sched_class->proc_tick(rq, proc)`。  
RR 和 Stride 的实现相同：剩余时间片大于 0 时减 1；减完后如果变成 0，就把 `need_resched` 设为 1。

指导书还在注释里预留了多核相关接口，例如负载均衡。当前实验只支持一个 CPU，这些接口没有实现，也不参与调度。

###### 1.3 为什么用函数指针，而不是写死一套调度函数

如果 `schedule` 直接调用固定的 `RR_enqueue`、`RR_pick_next`，那么框架就只能使用 RR。以后改成 Stride，必须修改 `schedule`、`wakeup_proc` 和时钟中断处理函数。

函数指针把“做什么”和“怎么做”分开：

- 框架只规定必须有初始化、入队、出队、选择、节拍处理这五个操作。
- 具体算法各自实现这五个操作。
- 框架通过 `sched_class` 指针调用当前算法，不需要知道算法内部用链表还是斜堆。

这样，`schedule` 的步骤保持不变：清标记、当前进程入队、选下一个、出队、必要时切换。变的只是 `sched_class` 指向哪一个对象。

---

##### 2. 运行队列结构体分析

###### 2.1 Lab5 没有 `struct run_queue`

Lab5 的 `kern/schedule/sched.h` 只有两个函数声明：

```c
void schedule(void);
void wakeup_proc(struct proc_struct *proc);
```

Lab5 的 `struct proc_struct` 也没有 `rq`、`run_link`、`time_slice`。  
Lab5 的 `schedule` 直接扫描全局进程链表 `proc_list`，找到第一个状态为 `PROC_RUNNABLE` 的进程。它没有单独的“等待运行的进程集合”。

所以，严格比较时：Lab5 没有运行队列结构体；Lab6 新增了 `struct run_queue`。

###### 2.2 Lab6 的 `struct run_queue`

```40:47:code/kern/schedule/sched.h
struct run_queue
{
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
};
```

**`run_list`**  
链表头。RR 把可运行进程挂在这条循环链表上。`list_entry_t` 是链表节点类型，节点里保存前一个节点和后一个节点的地址。

**`proc_num`**  
当前运行队列中的进程数量。入队加 1，出队减 1。

**`max_time_slice`**  
这个运行队列允许的最大时间片。`sched.h` 中 `MAX_TIME_SLICE` 的值是 5。进程入队时，如果剩余时间片为 0 或超过这个上限，就重新设为该值。

**`lab6_run_pool`**  
Stride 使用的斜堆根节点指针。斜堆为空时为 `NULL`。斜堆根节点对应的进程，就是当前 `stride` 最小的进程。

与运行队列配合，Lab6 的进程控制块增加了这些字段：

- `rq`：该进程当前所属的运行队列。不在队列中时为 `NULL`。
- `run_link`：该进程在 RR 链表中的节点。
- `time_slice`：该进程还剩多少个时钟节拍。
- `lab6_run_pool`：该进程在 Stride 斜堆中的节点。
- `lab6_stride`：该进程当前的 stride 值。
- `lab6_priority`：该进程的优先级。

###### 2.3 为什么 Lab6 要同时支持链表和斜堆

两种算法需要的组织方式不同。

RR 按进入队列的先后顺序选择进程。链表适合这种顺序：新进程接到队尾，选择时取队首。

Stride 每次选择当前 `stride` 最小的进程。如果只用链表，每次选择都要扫描全部可运行进程。斜堆是一种优先队列，可以直接给出当前最小元素，插入和删除也不需要扫描全部进程。

同一个 `struct run_queue` 同时保留 `run_list` 和 `lab6_run_pool`，是为了让 RR 和 Stride 共用同一个运行队列对象。当前使用 RR 时，主要维护 `run_list`。当前使用 Stride 时，主要维护 `lab6_run_pool`。框架不需要为每种算法准备一种完全不同的队列类型。

---

##### 3. 调度器框架函数分析

Lab6 的 `sched.c` 增加了四个内部指针和辅助函数，再改写三个对外函数。

**`timer_list`**  
定时器链表。`sched_init` 会初始化它。当前调度流程没有用它选择进程。

**`sched_class`**  
指向当前调度类的指针。

**`rq`**  
指向全局运行队列的指针。

**`__rq`**  
真正的全局运行队列对象。当前只有一个 CPU，所以只有一个运行队列。

**`sched_class_enqueue(proc)`**  
如果 `proc` 不是 `idleproc`，就调用当前调度类的 `enqueue`。空闲进程不进入运行队列。

**`sched_class_dequeue(proc)`**  
调用当前调度类的 `dequeue`。

**`sched_class_pick_next()`**  
调用当前调度类的 `pick_next`，返回选出的进程。

**`sched_class_proc_tick(proc)`**  
如果 `proc` 不是空闲进程，调用当前调度类的 `proc_tick`。如果是空闲进程，直接把 `need_resched` 设为 1。

###### 3.1 `sched_init`

Lab5 没有 `sched_init`。Lab6 新增它，负责建立调度框架的初始状态。

```51:81:code/kern/schedule/sched.c
void sched_init(void)
{
    list_init(&timer_list);
    // 按编译宏选择当前调度类
    rq = &__rq;
    rq->max_time_slice = MAX_TIME_SLICE;
    sched_class->init(rq);
    cprintf("sched class: %s\n", sched_class->name);
}
```

它做的事情是：

1. 初始化 `timer_list`。
2. 让 `sched_class` 指向某一个具体调度类。
3. 让 `rq` 指向全局队列 `__rq`。
4. 设置 `max_time_slice`。
5. 调用当前调度类的 `init`，把运行队列初始化为空。
6. 打印当前调度类的名字。

`sched_init` 自己不实现 RR，也不实现 Stride。它只选择一个调度类，再通过函数指针完成初始化。

###### 3.2 `wakeup_proc`

Lab5 的 `wakeup_proc` 只做两件事：把进程状态改成 `PROC_RUNNABLE`，把 `wait_state` 清 0。它不把进程放进任何运行队列，因为 Lab5 没有运行队列。

Lab6 在状态改完之后多了一步：

```83:104:code/kern/schedule/sched.c
void wakeup_proc(struct proc_struct *proc)
{
    assert(proc->state != PROC_ZOMBIE);
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        if (proc->state != PROC_RUNNABLE)
        {
            proc->state = PROC_RUNNABLE;
            proc->wait_state = 0;
            if (proc != current)
            {
                sched_class_enqueue(proc);
            }
        }
        else
        {
            warn("wakeup runnable process.\n");
        }
    }
    local_intr_restore(intr_flag);
}
```

名字含义：

- `proc`：要唤醒的进程。
- `PROC_ZOMBIE`：进程已经退出，等待父进程回收。已退出的进程不能被唤醒。
- `assert`：条件不成立时让内核报错停止。
- `intr_flag`：保存进入函数前中断是否开启。
- `local_intr_save`：关闭中断，避免修改进程状态时被打断。
- `PROC_RUNNABLE`：进程处于可运行状态。
- `state`：进程当前状态。
- `wait_state`：进程正在等待什么。唤醒后清 0。
- `current`：当前正在运行的进程。
- `warn`：打印警告。进程已经可运行却再次被唤醒时走这个分支。
- `local_intr_restore`：恢复进入函数前的中断状态。

Lab6 的变化是：进程变为可运行之后，如果它不是 `current`，就通过 `sched_class_enqueue` 放进当前调度类的运行队列。`wakeup_proc` 不关心这是链表还是斜堆。

###### 3.3 `schedule`

Lab5 的 `schedule` 从 `proc_list` 环形扫描，找到下一个 `PROC_RUNNABLE` 进程。选择规则写在 `schedule` 内部。

Lab6 的 `schedule` 不再扫描 `proc_list`：

```120:146:code/kern/schedule/sched.c
void schedule(void)
{
    bool intr_flag;
    struct proc_struct *next;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        if (current->state == PROC_RUNNABLE)
        {
            sched_class_enqueue(current);
        }
        if ((next = sched_class_pick_next()) != NULL)
        {
            sched_class_dequeue(next);
        }
        if (next == NULL)
        {
            next = idleproc;
        }
        next->runs++;
        if (next != current)
        {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
```

名字含义：

- `next`：即将运行的下一个进程。
- `need_resched`：是否需要重新调度。进入 `schedule` 后先清 0。
- `sched_class_enqueue(current)`：当前进程如果仍可运行，重新放回运行队列，等待下一轮选择。
- `sched_class_pick_next`：让当前算法选出下一个进程。
- `sched_class_dequeue`：把选中的进程移出运行队列。
- `idleproc`：空闲进程。队列为空时运行它。
- `runs`：该进程被调度的次数。
- `proc_run`：切换到指定进程。

###### 3.4 这三个函数如何与具体算法解耦

解耦的意思是：框架函数只安排调度步骤，不实现某一种选择规则。

- `sched_init` 只选择调度类，并调用它的 `init`。
- `wakeup_proc` 只把进程标成可运行，再调用当前调度类的 `enqueue`。
- `schedule` 只调用当前调度类的 `enqueue`、`pick_next`、`dequeue`。
- 时钟中断只调用 `sched_class_proc_tick`，再由当前调度类的 `proc_tick` 处理时间片。

因此，RR 改成 Stride 时，这三个框架函数的步骤可以保持不变。变化发生在 `sched_class` 指向哪一个对象，以及该对象内部如何维护队列。

---

##### 4. 调度类初始化流程

从内核启动到调度器初始化完成，顺序如下。

```text
OpenSBI 把控制权交给内核入口
  → kern_init()
    → 清空未初始化数据区
    → cons_init()：初始化控制台
    → dtb_init()：读取设备树
    → pmm_init()：初始化物理内存
    → pic_init()：初始化中断控制器
    → idt_init()：设置中断入口
    → vmm_init()：初始化虚拟内存
    → sched_init()：初始化调度器
    → proc_init()：创建 idleproc 和 initproc
    → clock_init()：启动时钟中断
    → intr_enable()：打开中断
    → cpu_idle()：空闲进程开始循环
```

`kern_init` 中与本问题直接相关的名字：

- `kern_init`：内核 C 代码的主初始化函数。
- `cons_init`：初始化串口输出。
- `dtb_init`：读取设备树，得到物理内存范围等信息。
- `pmm_init`：初始化物理页分配。调度器本身不分配页，但创建进程控制块需要内存。
- `pic_init`：初始化中断控制器。
- `idt_init`：设置陷入入口，之后中断才能进入 `trap`。
- `vmm_init`：初始化虚拟内存管理。
- `sched_init`：初始化调度框架。它必须在 `proc_init` 之前执行，因为之后创建的进程会被唤醒并加入运行队列。
- `proc_init`：初始化进程链表，创建 0 号空闲进程 `idleproc` 和 1 号初始化进程 `initproc`。
- `clock_init`：设置第一次时钟中断。调度器初始化完成之后，时钟中断才会开始驱动时间片。
- `intr_enable`：打开中断。
- `cpu_idle`：空闲进程的循环。它在 `need_resched` 为 1 时调用 `schedule`。

Lab5 的 `kern_init` 在 `vmm_init` 之后直接调用 `proc_init`。Lab6 在两者之间插入了 `sched_init`。

###### `default_sched_class` 如何与框架关联

`default_sched_class` 是 RR 调度类对象，定义在 `kern/schedule/default_sched.c`：

```96:103:code/kern/schedule/default_sched.c
struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init,
    .enqueue = RR_enqueue,
    .dequeue = RR_dequeue,
    .pick_next = RR_pick_next,
    .proc_tick = RR_proc_tick,
};
```

关联过程是：

1. `default_sched.h` 声明 `extern struct sched_class default_sched_class;`，让 `sched.c` 能引用这个对象。
2. `sched_init` 执行 `sched_class = &default_sched_class;`。`&` 表示取这个对象的地址。
3. 之后框架里的 `sched_class->init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick` 都会转到 RR 的对应函数。

当前仓库的真实代码是：如果编译时定义了 `USE_SCHED_RR`，才会执行上面这一步。不传宏时，`sched_init` 执行的是：

```c
sched_class = &stride_sched_class;
```

`stride_sched_class` 是 Stride 调度类对象。它和框架的关联方式与 `default_sched_class` 相同：都是把地址赋给同一个指针 `sched_class`。

---

##### 5. 进程调度流程

###### 5.1 流程图

![进程调度流程图](./images/diagram.png)

###### 5.2 按顺序说明

**第 1 步：时钟中断触发**

用户进程或内核代码正在运行时，时钟硬件产生 `IRQ_S_TIMER`。CPU 进入 `__alltraps`，用 `SAVE_ALL` 保存现场，然后调用 `trap`。

**第 2 步：进入中断处理**

`trap` 调用 `trap_dispatch`。因为这次是中断，所以进入 `interrupt_handler`。在 `IRQ_S_TIMER` 分支中：

1. `clock_set_next_event()`：安排下一次时钟中断。
2. `ticks++`：时钟计数加 1。
3. 如果 `current != NULL`，调用 `sched_class_proc_tick(current)`。

**第 3 步：调用 `proc_tick`**

`sched_class_proc_tick` 分两种情况：

- 当前进程不是 `idleproc`：调用当前调度类的 `proc_tick`。RR 和 Stride 都会减少 `time_slice`。时间片用完后，把 `need_resched` 设为 1。
- 当前进程是 `idleproc`：不走普通时间片逻辑，直接把 `need_resched` 设为 1。

到这里为止，还没有选择下一个进程，也没有切换进程。

**第 4 步：中断返回前检查是否调度**

`trap` 处理完中断后：

- 如果这次是从用户态进来的，并且 `current->need_resched` 为 1，就调用 `schedule`。
- 如果这次是从内核态进来的，`trap` 不在这里调用 `schedule`。空闲进程运行在内核态，所以它要等返回 `cpu_idle` 之后，再由循环检查 `need_resched` 并调用 `schedule`。

**第 5 步：`schedule` 调用调度类接口**

`schedule` 中的调用顺序是：

1. `current->need_resched = 0`
2. 如果当前进程仍是 `PROC_RUNNABLE`，调用 `sched_class_enqueue(current)`，内部再调用当前调度类的 `enqueue`
3. 调用 `sched_class_pick_next()`，内部再调用当前调度类的 `pick_next`
4. 如果选出了进程，调用 `sched_class_dequeue(next)`，内部再调用当前调度类的 `dequeue`
5. 如果没有选出进程，改选 `idleproc`
6. `next->runs++`
7. 如果 `next != current`，调用 `proc_run(next)` 切换进程

**第 6 步：中断返回**

`trap` 返回后，`RESTORE_ALL` 恢复寄存器，`sret` 返回。如果刚才已经切换进程，返回的是新进程保存的现场。

###### 5.3 `need_resched` 的作用

`need_resched` 是“现在应该重新选择进程”的标记。

- 为 0：当前进程还可以继续运行，不必立刻调度。
- 为 1：当前进程的时间片已经用完，或者当前是空闲进程，需要重新选择。

它的作用是把两件事分开：

- 时钟中断里只负责设置标记。中断处理过程中不直接做完整的进程切换。
- 等到合适的返回位置，再由 `trap` 或 `cpu_idle` 检查这个标记并调用 `schedule`。

`do_yield` 也会把 `need_resched` 设为 1。它表示进程主动要求让出 CPU，后续同样由返回路径调用 `schedule`。

如果没有这个标记，内核只能在每次时钟中断里立刻切换进程，或者完全不知道何时该切换。

---

##### 6. 调度算法切换机制

###### 6.1 添加 Stride 时需要改哪些代码

按指导书和当前实现，添加 Stride 至少涉及这些位置。

**1. 新增调度类实现文件**  
`kern/schedule/default_sched_stride.c` 实现：

- `proc_stride_comp_f`：比较两个进程的 `stride`
- `stride_init`
- `stride_enqueue`
- `stride_dequeue`
- `stride_pick_next`
- `stride_proc_tick`
- `stride_sched_class`

**2. 声明这个调度类**  
`kern/schedule/default_sched.h` 增加：

```c
extern struct sched_class stride_sched_class;
```

**3. 在 `sched_init` 中改选调度类**  
指导书要求把：

```c
sched_class = &default_sched_class;
```

改成：

```c
sched_class = &stride_sched_class;
```

否则系统仍然运行 RR。

当前仓库没有写死其中某一个，而是用编译宏选择：

- `USE_SCHED_RR`：选择 `default_sched_class`
- 不传宏：选择 `stride_sched_class`
- `USE_SCHED_FIFO`、`USE_SCHED_SJF`：选择 Challenge 1 新增的算法

**4. 不需要修改的部分**

下面这些函数在切换算法时可以保持不变：

- `schedule`
- `wakeup_proc`
- `sched_class_enqueue`
- `sched_class_dequeue`
- `sched_class_pick_next`
- `sched_class_proc_tick`
- `interrupt_handler` 的时钟中断分支

进程控制块里的 Stride 字段也不需要在切换时重新定义。这些字段在 `alloc_proc` 中已经初始化。

###### 6.2 为什么当前框架便于切换算法

原因有三点。

第一，所有算法都遵守同一组接口。框架只通过 `struct sched_class` 调用 `init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick`。新算法只要实现这五个函数，并填进一个新的 `sched_class` 对象，就可以接入。

第二，通用流程不包含具体选择规则。`schedule` 不知道下一个进程是队首，还是 `stride` 最小的进程。它只调用 `pick_next`。

第三，时钟中断也不绑定某一种算法。`interrupt_handler` 只调用 `sched_class_proc_tick`。时间片如何减少、何时设置 `need_resched`，由当前调度类决定。

因此，切换算法的主要工作是：实现新的调度类，然后让 `sched_init` 把 `sched_class` 指向它。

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
- 编译通过且`[Test RR Scheduler] PASS`
- 与框架联调后进程可按时间片轮转

**关键改进点总结：**
1. `[RELY]`/`[SPECIFICATION]` 对齐注入测试对 `max_time_slice` 的要求。
2. 明确 `pick_next` 只选不出队，出队由框架 `dequeue` 完成，避免双重删除。
3. 使用 `list_add_before` 实现队尾入队，保持 `run_link` / `rq` / `proc_num` 一致。

---

#### 1. 比较 Lab5 和 Lab6 中都存在、但实现不同的函数

这里比较 `kern/schedule/sched.c` 里的 `schedule`。它在两个实验中都是进程调度入口，但选择下一个进程的方式不同。

##### Lab5 的 `schedule` 

Lab5 没有 `struct sched_class`，也没有 `struct run_queue`。`schedule` 的实现是：

```38:70:origin/lab5:code/kern/schedule/sched.c
void schedule(void)
{
    bool intr_flag;
    list_entry_t *le, *last;
    struct proc_struct *next = NULL;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        last = (current == idleproc) ? &proc_list : &(current->list_link);
        le = last;
        do
        {
            if ((le = list_next(le)) != &proc_list)
            {
                next = le2proc(le, list_link);
                if (next->state == PROC_RUNNABLE)
                {
                    break;
                }
            }
        } while (le != last);
        if (next == NULL || next->state != PROC_RUNNABLE)
        {
            next = idleproc;
        }
        next->runs++;
        if (next != current)
        {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
```

执行步骤是：

1. 关闭中断，把 `current->need_resched` 清零。
2. 如果当前是 `idleproc`，从 `proc_list` 表头开始扫描；否则从 `current` 自己的 `list_link` 开始扫描。
3. 沿 `proc_list` 向后找第一个 `state == PROC_RUNNABLE` 的进程。
4. 扫完一圈仍找不到，就改选 `idleproc`。
5. `next->runs++`。若 `next` 不是 `current`，调用 `proc_run(next)`。

Lab5 的时间片也不在 `schedule` 里计算。时钟中断处理函数每累计 `TICK_NUM` 次时钟中断，就把 `current->need_resched` 设为 `1`。`TICK_NUM` 在 Lab5 中是 `100`。

##### Lab6 的 `schedule` 

```125:151:os-lab/code/kern/schedule/sched.c
void schedule(void)
{
    bool intr_flag;
    struct proc_struct *next;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        if (current->state == PROC_RUNNABLE)
        {
            sched_class_enqueue(current);
        }
        if ((next = sched_class_pick_next()) != NULL)
        {
            sched_class_dequeue(next);
        }
        if (next == NULL)
        {
            next = idleproc;
        }
        next->runs++;
        if (next != current)
        {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
```

执行步骤是：

1. 关闭中断，把 `current->need_resched` 清零。
2. 如果 `current` 仍是 `PROC_RUNNABLE`，调用 `sched_class_enqueue(current)`。当前类是 RR 时，这会进入 `RR_enqueue`，把当前进程放回队尾。`idleproc` 会被 `sched_class_enqueue` 跳过。
3. 调用 `sched_class_pick_next()`。当前类是 RR 时，这会进入 `RR_pick_next`，取出队首进程。
4. 如果选出的进程不是空，调用 `sched_class_dequeue(next)`，把它移出运行队列。
5. 如果队列为空，`next` 为 `NULL`，改选 `idleproc`。
6. `next->runs++`。若 `next` 不是 `current`，调用 `proc_run(next)`。

后面的 `runs++` 和 `proc_run` 与 Lab5 相同。变化集中在“如何选出 `next`”。

##### 为什么必须改

Lab6 把“通用调度流程”和“具体调度算法”分开。`schedule` 只负责固定步骤：清标记、把仍可运行的当前进程放回队列、按当前算法选进程、必要时切换。选哪个进程，由当前 `sched_class` 决定。

RR 要求：可运行进程排在 `run_list` 上，队尾入队，队首选出；时间片用完后，仍可运行的进程回到队尾。这些信息只存在于运行队列里，不存在于 Lab5 的扫描方式里。

Stride 要求每次选择当前 `lab6_stride` 最小的进程。`lab6_stride` 是进程的当前跨步值。这个规则同样不能靠扫描 `proc_list` 并取第一个 `PROC_RUNNABLE` 来完成。

所以 `schedule` 必须改成调用调度类接口。这样更换算法时，只更换 `sched_class` 指向的对象，不用重写 `schedule` 的主流程。

##### 如果不改，会有什么问题

如果 Lab6 继续使用 Lab5 的 `schedule`：

1. `RR_enqueue`、`RR_pick_next`、`RR_dequeue` 即使已经实现，也不会被 `schedule` 调用。运行队列里的顺序不会决定下一个运行的进程。
2. 选择仍然取决于 `proc_list` 上的排列，以及谁的 `state` 是 `PROC_RUNNABLE`。这不能保证 RR 的队首规则，也不能保证 Stride 的最小 `stride` 规则。
3. 时间片用完后，当前进程如果仍可运行，Lab5 的扫描会从它的下一个进程继续找。它不会先按 RR 规则回到队尾，再从队首重新选择。
4. `wakeup_proc` 在 Lab6 中会把新唤醒的进程加入运行队列。若 `schedule` 不从运行队列取进程，唤醒后的入队结果不会影响实际调度。
5. 功能模块三切换到 Stride 后，优先级不会生效。`priority` 程序里不同优先级的子进程得到的 CPU 时间不会按优先级分开。

`schedule` 本身不计算 `time_slice`。`time_slice` 是进程剩余时间片。时间片由时钟中断路径上的 `proc_tick` 消耗。但如果 `schedule` 不改，即使 `RR_proc_tick` 正确设置了 `need_resched`，随后的选进程仍然走 Lab5 的链表扫描，RR 模块无法完成一次完整调度。

---

#### 2. 提示词生成的 RR 调度模块如何实现各项接口

##### `RR_init`：初始化运行队列

```22:28:os-lab/code/kern/schedule/default_sched.c
static void
RR_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}
```

`list_init(&(rq->run_list))` 建立空循环链表。`proc_num` 设为 `0`。`max_time_slice` 设为 `MAX_TIME_SLICE`。

提示词要求初始化后队列为空、进程数为 0。当前实现还额外设置了 `max_time_slice`。原因是注入测试会先把整个 `test_rq` 清零，再直接调用 `init`，然后检查 `max_time_slice == MAX_TIME_SLICE`。`test_rq` 是测试里临时构造的运行队列。如果 `RR_init` 不写这个字段，测试会失败。

##### `RR_enqueue`：队尾入队，并处理无效时间片

```34:47:os-lab/code/kern/schedule/default_sched.c
static void
RR_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    list_add_before(&(rq->run_list), &(proc->run_link));

    if (proc->time_slice == 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->proc_num++;
}
```

**关键链表操作：**  
`list_add_before(&(rq->run_list), &(proc->run_link))` 把进程节点插到头节点 `run_list` 前面。因为链表是循环的，头节点前面就是当前最后一个节点之后，所以这是队尾入队。之后 `list_next(&(rq->run_list))` 仍然指向最早进入、尚未被选中的队首进程。

**边界情况：**

1. **重复入队。** `assert(list_empty(&(proc->run_link)))` 要求该进程当前不在队列中。如果它已经挂在链表上，再次插入会破坏链表，断言会拦住这种情况。
2. **时间片无效。** `alloc_proc` 把新建进程的 `time_slice` 设为 `0`。时间片用完后，`time_slice` 也是 `0`。另外，若 `time_slice` 大于 `max_time_slice`，也视为无效。这两种情况下，入队时重新赋值为 `rq->max_time_slice`。
3. **时间片仍然有效。** 若 `time_slice` 是 1 到 5 之间的剩余值，入队时不改。进程可以继续使用尚未用完的时间片。
4. **状态一致。** 入队后必须同时满足：`run_link` 已在链表上，`proc->rq` 指向该队列，`proc_num` 加 1。只改其中一项，后续出队和计数会对不上。

##### `RR_dequeue`：把指定进程移出队列

```52:58:os-lab/code/kern/schedule/default_sched.c
static void
RR_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    rq->proc_num--;
}
```

**关键链表操作：**  
`list_del_init(&(proc->run_link))` 先把该节点从 `run_list` 摘下，再调用 `list_init`。出队后 `list_empty(&(proc->run_link))` 重新为真，这个进程以后可以再次入队。

**边界情况：**

1. 断言要求 `run_link` 当前在链表上，并且 `proc->rq == rq`。对不在队列中的进程出队，或者从错误的队列出队，都会被拦住。
2. 出队后 `proc_num` 减 1。队列成员集合和计数保持一致。
3. 当前实现没有把 `proc->rq` 改回空指针。判断进程是否还在队列中，主要看 `run_link` 是否为空。下次入队时，`RR_enqueue` 会再次执行 `proc->rq = rq`。

`schedule` 的顺序是先 `pick_next`，再 `dequeue`。所以 `RR_dequeue` 删除的是刚刚被选中的进程，通常是当时的队首进程。

##### `RR_pick_next`：选出队首，空队列返回 `NULL`

```64:73:os-lab/code/kern/schedule/default_sched.c
static struct proc_struct *
RR_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    if (le != &(rq->run_list))
    {
        return le2proc(le, run_link);
    }
    return NULL;
}
```

**`list_entry_t`**  
链表节点类型。

**`le`**  
局部变量，保存 `list_next` 得到的节点地址。

**关键链表操作：**  
`list_next(&(rq->run_list))` 取出头节点后面的第一个节点，也就是队首进程的 `run_link`。链表上保存的是 `run_link` 地址，不是进程控制块地址，所以再用 `le2proc(le, run_link)` 找回对应的 `proc_struct`。

**边界情况：**

1. **队列非空。** `le` 不等于 `&(rq->run_list)`，返回队首进程。函数不修改链表，不减少 `proc_num`，也不消耗 `time_slice`。
2. **队列为空。** `run_list` 的下一个节点仍是自己，函数返回 `NULL`。`schedule` 看到空指针后改选 `idleproc`。

如果 `RR_pick_next` 自己也删除节点，`schedule` 随后再调用 `RR_dequeue`，同一个进程会被删除两次。当前实现把“选出”和“移出”分开，与框架约定一致。

##### `RR_proc_tick`：消耗时间片，耗尽时设置 `need_resched`

```79:90:os-lab/code/kern/schedule/default_sched.c
static void
RR_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}
```

**调用路径：**  
时钟中断到来后，`interrupt_handler` 处理 `IRQ_S_TIMER`，再调用 `sched_class_proc_tick(current)`。`IRQ_S_TIMER` 是监督模式时钟中断。若当前进程不是 `idleproc`，框架调用 `RR_proc_tick`。

**参数 `rq`：**  
函数签名保留了运行队列参数，函数体没有使用它。时间片和 `need_resched` 都记录在进程控制块上。

**边界情况：**

1. **仍有剩余时间片。** `time_slice > 0` 时先减 1。减完后若仍大于 0，不设置 `need_resched`，当前进程继续运行。
2. **本次节拍后耗尽。** 减 1 后变成 0，第二个判断成立，设置 `need_resched = 1`。
3. **进入函数时已经是 0。** 第一个判断不会继续减，避免把正数减成需要额外处理的异常路径；第二个判断仍会设置 `need_resched`，避免漏掉重新调度。
4. **空闲进程。** `sched_class_proc_tick` 遇到 `idleproc` 时不调用 `RR_proc_tick`，而是直接设置 `idleproc->need_resched = 1`。这样 `cpu_idle` 可以在有其他进程就绪后调用 `schedule`。`cpu_idle` 是空闲进程的主循环。

`RR_proc_tick` 只设置标记，不在中断里直接切换进程。进程从用户态返回前，`trap` 发现 `current->need_resched` 为 1 时才调用 `schedule`。`trap` 是陷入处理函数。

##### `default_sched_class`：接入框架

```96:103:os-lab/code/kern/schedule/default_sched.c
struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init,
    .enqueue = RR_enqueue,
    .dequeue = RR_dequeue,
    .pick_next = RR_pick_next,
    .proc_tick = RR_proc_tick,
};
```

---

#### 3. `make grade` 结果，以及 QEMU 中观察到的调度现象

![make grade 结果](./images/make_grade.jpg)

各项含义：

- `lab6 injection complete`：评分脚本已把 RR、Stride 单元测试注入 `sched_init`。
- `priority`：本次评分启动的用户程序。评分过程会加载 `user/priority.c`，不依赖普通 `make qemu` 默认加载的 `exit`。
- `-RR Scheduler: OK`：RR 单元测试通过。测试检查 `default_sched_class.name` 是否为 `"RR_scheduler"`，并检查 `init`、`enqueue`、`pick_next`、`proc_tick`、`dequeue`。
- `-Stride Scheduler: OK`：Stride 单元测试通过。`make grade` 会同时检查两套调度类接口，与当前运行时选中 RR 还是 Stride 无关。
- `-check output: OK`：启动阶段的内存管理和时钟初始化输出齐全。
- `Total Score: 60/60`：总分 60，全部通过。

![QEMU 运行截图](./images/RR：make%20qemu.jpg)

可以观察到这些调度现象：

1. **当前调度类是 RR。** 启动后打印 `sched class: RR_scheduler`。`sched_init` 已经调用 `RR_init`，并选中 `default_sched_class`。
2. **时钟中断已经建立。** 随后打印 `++ setup timer interrupts`。之后每个时钟节拍都可以进入 `RR_proc_tick`，减少当前进程的 `time_slice`。
3. **用户程序 `exit` 被成功加载。** `kernel_execve: pid = 2, name = "exit".` 表示 2 号进程开始执行 `exit`。`Breakpoint` 来自 `kernel_execve` 使用的 `ebreak` 路径。
4. **父进程创建子进程后，两个进程都被调度运行。** 父进程先打印 `I am the parent. Forking the child...` 和 `I am parent, fork a child pid 3`，然后进入 `waitpid` 等待。此时父进程变为不可运行，调度器选择子进程。子进程打印 `I am the child.`。
5. **子进程主动让出 CPU 后，父进程能够重新获得 CPU。** `exit.c` 中子进程连续调用多次 `yield()`。`yield` 只把当前进程的 `need_resched` 设为 1，真正的 `schedule` 发生在返回用户态之前。子进程多次让出后退出。父进程被唤醒，`waitpid` 成功，打印 `waitpid 3 ok.` 和 `exit pass.`。

---

#### 4. Round Robin 的优缺点，以及时间片大小的影响

##### 优点

1. **各可运行进程获得的 CPU 机会接近。** 只要进程一直处于可运行状态，它就会按队列顺序反复得到时间片。上面 QEMU 里五个子进程的 `acc` 接近，就是这个结果。
2. **一个进程不能一直占着 CPU 不放。** 时间片用完后，`RR_proc_tick` 设置 `need_resched`，随后 `schedule` 可以换到其他进程。其他进程的等待时间有上限，这个上限和可运行进程数量、时间片长度有关。
3. **实现规则直接对应链表操作。** 入队用队尾，选择用队首，出队删除指定节点。`RR_pick_next` 不需要扫描全部进程，也不需要比较优先级。
4. **响应较均匀。** 交互较多、每次运行时间较短的进程，不必等到前面某个长进程全部结束才运行。

##### 缺点

1. **不区分进程优先级。** 当前 RR 不读取 `lab6_priority`。需要更多 CPU 的进程和需要更少 CPU 的进程，得到的时间片次数接近。
2. **进程切换有额外开销。** 每次时间片用完，都可能调用 `proc_run` 保存和恢复上下文，并切换页表。进程很多、时间片又短时，CPU 会把更多时间花在切换上。
3. **对长作业和短作业一视同仁。** 短作业也要按队列等待。它的完成时间会受到同时可运行的其他进程数量影响。
4. **当前实现是单队列、单处理方式。** 所有可运行进程共用一个 `run_list`。它没有按优先级分成多个队列，也没有为多个 CPU 分别维护队列。

##### 时间片大小如何影响系统性能

当前时间片长度由 `MAX_TIME_SLICE` 和 `rq->max_time_slice` 决定。一次时钟中断对应一个节拍，`RR_proc_tick` 每次把 `time_slice` 减 1。

**时间片偏小：**

- 进程更快用完时间片，`need_resched` 更频繁变为 1，`schedule` 和 `proc_run` 更常执行。
- 每个进程等待下一次运行的间隔通常更短，交互响应更快。
- 切换次数增加。如果时间片小到接近一次切换本身所需的时间，有效计算时间的比例会下降。
- 若时间片等于 1，每个时钟节拍都可能触发重新调度。

**时间片偏大：**

- 切换次数减少，CPU 可以把更多时间用于进程本身的计算。
- 一个进程连续占用 CPU 的时间变长。其他可运行进程要等待更久才能得到下一次运行机会。
- 若时间片大到接近某些进程一次运行所需的全部时间，RR 的实际效果会接近“一个进程运行较长时间后才轮到下一个”。
- 当前默认值是 5。它让每个进程连续运行最多 5 个时钟节拍，然后才允许轮转。

**还需要同时考虑的量：**

**时钟节拍间隔**  
由时钟中断的设置决定。时间片数值相同，若每个节拍代表的真实时间更长，进程一次连续运行的真实时间也更长。

**可运行进程数量 `proc_num`**  
在时间片长度固定时，可运行进程越多，一个进程从回到队尾到再次被选中，中间通常要等待更多其他进程先运行完各自的时间片。

选择时间片时，要在两件事之间取一个具体数值：切换开销，以及其他进程的等待时间。当前实验把这个数值固定为 5，没有在运行过程中动态调整。

---

#### 5. 拓展思考

##### 如果要让 AI 生成支持优先级的 RR 调度器，提示词应如何修改

1. **任务目标**  
   写明：优先级高的进程应获得更多 CPU 时间。不能再只写“较为均等的 CPU 机会”。

2. **`[RELY]` 增加字段**  
   写明 `struct proc_struct` 中已有 `uint32_t lab6_priority`。还要写明 `lab6_set_priority` 的约定：传入 0 时，内核把优先级设为 1；数值越大，优先级越高。  
   **`lab6_set_priority`** 是内核中设置当前进程优先级的函数。  
   **`uint32_t`** 是 32 位无符号整数类型。

3. **明确优先级如何改变 RR 规则**  
   必须选定一种可检查的规则，并写进 `[SPECIFICATION]`：多个就绪队列：每个优先级一条链表，选择时从高优先级队列的队首取进程；同一优先级内部仍按 RR 轮转。  

4. **修改五个接口的后置条件**  
   - `RR_init`：若使用多队列，要初始化每一条队列，不能只初始化一条 `run_list`。  
   - `RR_enqueue`：除了维护 `run_link`、`rq`、`proc_num`、`time_slice`，还要按 `lab6_priority` 决定放入哪条队列，或决定本次时间片长度。优先级为 0 时要有确定处理，避免未设置优先级的进程永远得不到运行。  
   - `RR_pick_next`：返回值必须符合选定的优先级规则。高优先级队列非空时，不能先选低优先级进程。  
   - `RR_proc_tick`：仍要在时间片耗尽时设置 `need_resched`。  
   - `default_sched_class.name`：若仍要兼容当前注入测试，名字必须继续是 `"RR_scheduler"`。

5. **增加边界情况**  
   优先级为 0、优先级相同、高优先级进程不断进入导致低优先级进程长时间得不到 CPU、空队列、重复入队、时间片耗尽。  
   避免饥饿，提升低优先级进程。

6. **增加可观察的验收条件**  
   编译后运行 `priority`，高优先级子进程的 `acc` 应大于低优先级子进程的 `acc`。同时保留原来的链表一致性要求：`run_link`、`rq`、`proc_num` 必须一致。

7. **不要让 RR 模块直接改 `schedule`**  
   继续要求通过 `default_sched_class` 接入框架。优先级规则放在入队和选择函数中实现。

##### 当前生成的实现是否支持多核调度

当前实现不支持多核调度。

1. **只有一个全局运行队列。** `sched.c` 里只有 `static struct run_queue __rq;`，以及指向它的 `rq`。`__rq` 是这个唯一运行队列对象。没有“每个 CPU 一个运行队列”的数组。
2. **只有一个 `current`。** 系统只记录一个正在运行的进程。多核时，每个 CPU 都需要自己的当前进程。
3. `sched.h` 中 `load_balance` 和 `get_proc` 被注释掉，并写着 `for SMP support in the future`。`SMP` 表示对称多处理，也就是多个 CPU 共同运行同一个内核。`load_balance` 表示在多个运行队列之间迁移进程。`get_proc` 表示从一个运行队列取出若干进程，供负载均衡使用。
4. **没有运行队列锁。**没有实现 `rq_lock`。`rq_lock` 是保护运行队列的锁。单核且调度期间关闭中断时，可以暂时不用这把锁。多核时，两个 CPU 可能同时修改同一条 `run_list`。
5. **QEMU 启动信息显示 `Platform HART Count: 1`。** `HART` 是 RISC-V 里的硬件线程，这里对应一个 CPU 执行流。当前实验环境按单核启动。

##### 如果不支持多核，提示词还需要增加哪些要求

1. **每个 CPU 一个运行队列。** 写明运行队列数量等于 CPU 数量。每个 CPU 只从自己的队列选择进程。需要能取得当前 CPU 编号的接口。
2. **每个 CPU 记录自己的当前进程。** 不能只保留一个全局 `current`。
3. **给运行队列加锁。** 入队、出队、选择、修改 `proc_num` 之前必须获得该队列的锁，完成后再释放。提示词要写明锁的名字、获取顺序，以及持锁期间不能睡眠。
4. **实现或预留负载均衡。** 若一个 CPU 的队列为空，而另一个 CPU 的队列里有多个进程，需要能把进程移到空闲 CPU 的队列。
5. **时钟节拍按 CPU 处理。** 每个 CPU 的时钟中断只减少该 CPU 当前进程的 `time_slice`，只设置该进程的 `need_resched`。
6. **空闲进程按 CPU 区分。** 每个 CPU 在自己的队列为空时运行自己的空闲进程，不能所有 CPU 共用同一个 `idleproc` 执行流。
7. **验收条件。** 两个 CPU 同时入队、出队时，链表不能损坏，`proc_num` 不能算错；一个 CPU 上的时间片耗尽，不能错误修改另一个 CPU 当前进程的 `need_resched`。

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
- `[Test Stride Scheduler] PASS`
- `make grade` **Total Score: 60/60**
- `priority` 输出中 `child pid` 的 `acc` 随优先级升高而增大（例如 priority 5→5700000，priority 1→1928000），`sched result` 显示比例关系

**关键改进点总结：**
1. `[SPECIFICATION]` 明确溢出安全比较与 `priority==0` 防除零。
2. `BIG_STRIDE` 取 `0x7FFFFFFF`，满足手册对 32 位无符号 stride 差值上界的要求。
3. 环境侧补齐 `entry.S` 与 macOS `grade.sh`，否则算法正确也测不出来。

---


#### Stride 调度算法课后题

##### 1.1 它要解决的问题

CPU 同一时刻只能运行一个进程。多个进程都想运行时，内核要决定下一个运行谁。

**RR（Round Robin，时间片轮转）** 的做法是：每个可运行进程轮流使用一段固定长度的 CPU 时间。这段固定长度叫**时间片**。所有进程充分使用自己的时间片时，它们得到的 CPU 时间大致相等。

有时希望不同进程得到不同比例的 CPU 时间。例如进程 A 的优先级是 2，进程 B 的优先级是 1，希望 A 得到的时间大约是 B 的两倍。

**Stride Scheduling（步幅调度）** 就是按这个目标设计的算法：经过足够多次调度后，每个进程被选中的次数与它的优先级成正比。优先级越大，被选中的次数越多。

这个算法两个特点：

- **可控性：** 调度次数与优先级成正比，这一点可以证明。
- **确定性：** 如果不考虑时钟中断打断，同样的进程集合和同样的初始值，下一次选谁是确定的，结果可以重复出现。

##### 1.2 每个进程要记住的两个数

对每个可运行进程，算法保存两个整数。

**`stride`（当前步幅值）**

表示这个进程到目前为止已经“走过”的调度进度。数值越小，表示这个进程相对越应该被选中。

在本实验的代码里，这个值保存在进程控制块的字段 `lab6_stride` 中。进程控制块就是 `struct proc_struct`，用来保存一个进程的全部管理信息。

**`pass`（步长）**

表示这个进程被选中一次之后，`stride` 要增加多少。`pass` 由优先级决定，优先级越大，`pass` 越小。

计算方式是：

```text
pass = BIG_STRIDE / priority
```

- `BIG_STRIDE`：预先规定的一个很大的正整数常量。
- `priority`：该进程的优先级。本实验代码把它存在 `lab6_priority` 中。

优先级越大，除法得到的 `pass` 越小。被选中后 `stride` 只增加较少的数值，所以它更容易再次成为当前最小的 `stride`，从而再次被选中。

本实验代码里：

```c
#define BIG_STRIDE 0x7FFFFFFF
```

`0x7FFFFFFF` 等于 \(2^{31}-1\)，也就是 2147483647。选择这个值的原因，见后面“溢出”一节。

##### 1.3 算法的四个步骤

**第 1 步：准备初始值**

每个刚进入可运行状态的进程都有一个当前 `stride`，以及由优先级算出的 `pass`。

本实验在 `alloc_proc` 里把 `lab6_stride` 初始化为 0。优先级由用户程序通过 `lab6_set_priority` 设置。在用户程序调用它之前，`lab6_priority` 为 0。

**第 2 步：选择下一个进程**

从当前所有可运行进程中，选出 `stride` 最小的那个。

**第 3 步：更新被选中进程的 `stride`**

该进程的 `stride` 增加自己的 `pass`：

```text
P.stride = P.stride + BIG_STRIDE / P.priority
```

这里 `P` 表示刚被选中的那个进程。

**第 4 步：该进程运行一段时间后，回到第 2 步**

本实验用时间片控制“运行一段时间”。当前进程用完时间片后，设置重新调度标记，内核再调用 `schedule` 去选下一个进程。

##### 1.4 为什么这样能保证比例

设进程 P 的优先级是 `priority`，被选中了 `n` 次。每次增加的步长是：

```text
pass = BIG_STRIDE / priority
```

那么它的 `stride` 大约增加了：

```text
n * BIG_STRIDE / priority
```

调度器每次都选当前 `stride` 最小的进程，所以各个进程的 `stride` 会互相追赶，长期看处于接近的水平。若进程 P 和进程 Q 的 `stride` 增长量接近，则：

```text
n_P / priority_P  ≈  n_Q / priority_Q
```

也就是：

```text
n_P / n_Q  ≈  priority_P / priority_Q
```

因此，选中次数之比接近优先级之比。

当 `P.pass = BigStride / P.priority`，并且优先级大于 1 时，分配到的时间与优先级成正比。本实验的测试程序 `priority.c` 使用的优先级是 1 到 5。代码里如果优先级等于 0，会按 1 来计算，避免除以 0。

##### 1.5 `stride` 溢出时为什么不能直接比较

`lab6_stride` 的类型是 `uint32_t`，即无符号 32 位整数。它的范围是 0 到 \(2^{32}-1\)。`stride` 会一直增加，增加到最大值之后会回到 0 附近。这种现象叫**溢出**。

溢出之后，如果直接按无符号数的大小比较，可能选错进程。

用 16 位无符号整数举例，原理相同。假设比较的是 16 位，最大值是 65535。某个时刻：

- 进程 A 的 `stride` 是 98
- 进程 B 的 `stride` 是 65535

直接比较会认为 `98 < 65535`，于是选 A。但按算法的理论进度，65535 再增加之后溢出成了 98，98 其实走在 65535 前面。正确结果应该是 98 大于 65535。

处理方法是：不要直接比较两个无符号数，而是计算有符号差值。

```text
98 - 65535
```

这个结果如果用 16 位有符号整数表示，会得到 99。99 大于 0，因此判定 98 大于 65535。这个判定与理论进度一致。

本实验的比较函数就是这样做的，只是整数宽度从 16 位换成了 32 位。

这种比较要成立，需要任意两个进程的 `stride` 之差不超过有符号整数能表示的范围。

```text
STRIDE_MAX - STRIDE_MIN <= PASS_MAX
```

- `STRIDE_MAX`：当前所有进程里最大的 `stride`
- `STRIDE_MIN`：当前所有进程里最小的 `stride`
- `PASS_MAX`：当前所有进程里最大的 `pass`

只要 `BIG_STRIDE` 取得足够小，任意两个 `stride` 的差值就能落在有符号 32 位整数的表示范围内。本实验取 `0x7FFFFFFF`，正好是 32 位有符号整数的最大值。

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

RR的截图和结果在上文分析过了，这里只有Stride的：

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
