# Lab6 功能模块三提示词：Stride Scheduling 调度算法

依据实验指导书（在线版，非本地笔记）：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块三](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_1_exercises.html)
- [stride调度算法 · 基本思路](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_5_1_base_method.html)
- [使用优先队列实现 Stride Scheduling](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_5_2_priority_queue.html)
- [调度算法框架](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_3_3_schedule.html)
- [项目组成](http://oslab.mobisys.top/lab2026/_book/lab6/lab6_2_2_structure.html)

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
