# Lab6 功能模块二提示词：Round Robin 调度算法

依据实验指导书（在线版，非本地笔记）：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块二](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html)
- [调度算法框架](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_3_schedule.html)
- [RR调度算法实现](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_4_RR.html)
- [项目组成](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_2_structure.html)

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
