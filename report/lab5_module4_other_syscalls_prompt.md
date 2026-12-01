# Lab5 功能模块四提示词：其余系统调用功能

依据实验指导书：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_2_1_exercises.html)
- [系统调用实现](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_3_3_syscall.html)

````markdown
[PROMPT]
**任务**：修改 `kern/process/proc.c`（如声明需同步则同时修改 `kern/process/proc.h`），完成「其余系统调用」功能模块。

本模块负责把用户态最常见的三类进程控制动作落到内核中，分别是进程退出、主动让出 CPU 和终止指定进程，形成
`sys_exit → do_exit`、`sys_yield → do_yield`、`sys_kill → do_kill` 三条入口，并与 `do_wait`、调度器、`PF_EXITING` 状态机共同闭合进程生命周期。

- `do_exit`：处理当前进程结束时的资源回收与状态切换。释放当前进程不再需要的用户地址空间，标记为僵尸态并记录退出码，通知父进程来回收；同时把自己的子进程过继给 `initproc`，最后让出 CPU 且永不返回。
- `do_yield`：把当前进程标记为需要重新调度，让调度器尽快为它寻找新的运行机会。
- `do_kill`：向目标进程打上退出意图标记，使其在合适的时机结束执行并进入退出流程。

本模块不负责：系统调用分发层（`exception_handler`/`syscall`/`sys_exit`/`sys_yield`/`sys_kill` 的编号与参数传递，模块一）；`do_fork`/`do_wait`/`do_execve` 等进程管理函数本体（模块二、模块三）；trap 返回路径（工程已有框架）。可调用这些接口，但不得在本任务中改写其约定。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在标记为「lab5」/「YOUR CODE」的占位位置补全。
- 只修改 `do_exit`、`do_yield`、`do_kill` 及必要的 static 辅助函数；不得改动 `struct proc_struct`、`struct mm_struct`、`struct trapframe` 的字段布局定义。
- 不得让 `idleproc` 和 `initproc` 退出。
- `do_exit` 不得释放自己的内核栈与 PCB——它们留给父进程在 `do_wait` 中回收。
- 凡是涉及进程状态转换、家族链、hash 表、mm 引用计数的修改，都必须在合适的临界区内完成，不得在临界区之外留下半更新状态。
- 不得引入与本模块无关的功能，不得用「直接返回成功」的方式绕过资源回收或状态切换。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准；宏名、字段名、函数签名必须与工程一致。本工程页目录基址字段为 `current->pgdir`，加载页表用 `lsatp`，boot 页表为 `boot_pgdir_pa`，子进程回收在 `do_wait` 中完成，不得凭记忆改写。

[RELY]
```c
// 进程状态 / 标志 / 等待语义
enum proc_state { PROC_UNINIT, PROC_SLEEPING, PROC_RUNNABLE, PROC_ZOMBIE };
#define PF_EXITING      0x00000001
#define WT_INTERRUPTED  0x80000000
#define WT_CHILD        (0x00000001 | WT_INTERRUPTED)
#define E_INVAL         3   // 目标进程不存在
#define E_KILLED        9   // 进程已在退出中

struct proc_struct {
    enum proc_state state;
    int pid;
    uintptr_t kstack;
    volatile bool need_resched;
    struct proc_struct *parent;
    struct mm_struct *mm;
    struct context context;
    struct trapframe *tf;
    uintptr_t pgdir;                // 页目录物理地址
    uint32_t flags;                 // PF_EXITING 等
    int exit_code;                  // 发送给父进程
    uint32_t wait_state;            // WT_CHILD / WT_INTERRUPTED
    struct proc_struct *cptr, *yptr, *optr; // 子进程 / 兄弟链
};
extern struct proc_struct *idleproc, *initproc, *current;

// 已有可调用接口（本模块只组合，不重写其语义）
void schedule(void);                    // 选下一个进程并 switch_to，可能不返回
void wakeup_proc(struct proc_struct *proc); // 置 PROC_RUNNABLE、清 wait_state（内部自带临界区）
struct proc_struct *find_proc(int pid); // 在 hash 表中按 pid 查找
int mm_count_dec(struct mm_struct *mm);
void exit_mmap(struct mm_struct *mm);   // 要求 mm_count == 0
void put_pgdir(struct mm_struct *mm);
void mm_destroy(struct mm_struct *mm);
void lsatp(uintptr_t pgdir_pa);
void flush_tlb(void);
uintptr_t boot_pgdir_pa;
#define local_intr_save(x)    do { x = __intr_save(); } while (0)
#define local_intr_restore(x) __intr_restore(x);

// 与 do_exit 配套的状态机（本模块只依赖，不实现）
// trap.c 从内核外返回用户态前：
//   if (current->flags & PF_EXITING) do_exit(-E_KILLED);
//   if (current->need_resched) schedule();
// do_wait：找到僵尸子进程后 unhash_proc + remove_links，再 put_kstack + kfree(proc)
```

[GUARANTEE]
```c
int do_exit(int error_code);   // kern/process/proc.c
int do_yield(void);            // kern/process/proc.c
int do_kill(int pid);          // kern/process/proc.c
```

不得新增改变公开 ABI 的接口；可以添加仅本模块内部使用的 static 辅助函数。

[SPECIFICATION]
## do_exit
**Pre-Condition**:
- `current` 是正在退出的进程；它可能持有用户 mm（用户进程），也可能不持有（内核线程）。
- `current` 不是 `idleproc`，也不是 `initproc`。

**Post-Condition**:
- 若 `current->mm != NULL`：
  - 先切回内核页表（`lsatp(boot_pgdir_pa)` + `flush_tlb()`）；
  - 对 mm 引用计数减一，只有计数降到 0 时才依次 `exit_mmap` → `put_pgdir` → `mm_destroy`；
  - 把 `current->mm` 置空、`current->pgdir` 指向 `boot_pgdir_pa`。
- `current->state = PROC_ZOMBIE`，`current->exit_code = error_code`。
- 若父进程正在以 `WT_CHILD` 等待，则唤醒父进程。
- 把当前进程的所有子进程过继给 `initproc`，正确维护 `cptr/yptr/optr` 与 `parent`；若其中有僵尸子进程且 `initproc` 正在等待，则唤醒 `initproc`。
- 调用 `schedule()` 让出 CPU，此后永不返回；若意外返回则 `panic`。
- 不释放自己的内核栈与 PCB；它们由父进程在 `do_wait` 中回收。

  **Case 1（`idleproc` 或 `initproc` 试图退出）**:
  - 直接 `panic`，不得继续执行退出流程。

  **Case 2（有用户 mm，且引用计数降为 0）**:
  - 释放页映射、页目录与 mm 本身。

  **Case 3（有用户 mm，但仍被其他线程共享，计数 > 0）**:
  - 只减少引用计数，不释放 mm 及其页。

  **Case 4（无用户 mm，内核线程退出）**:
  - 跳过地址空间处理，直接进入僵尸化与调度。

  **Case 5（有父进程在等待）**:
  - 父进程被唤醒后由 `do_wait` 完成僵尸回收。

  **Case 6（有子进程）**:
  - 全部过继给 `initproc`，保证它们退出后仍有人回收。

**Requirements**:
- 「切回内核页表」必须发生在释放用户页表之前，否则释放后仍使用旧 satp 访问会出错。
- 顺序约束：先处理 mm 引用计数与资源，再置 `PROC_ZOMBIE`、写 `exit_code`，再唤醒父进程、过继子进程。
- 家族链修改必须关中断完成；`wakeup_proc` 自带临界区，但链表本身的一致性由调用者保证。
- 不得调用 `unhash_proc`/`remove_links` 提前把自己从进程结构中摘除；这些动作属于父进程的 `do_wait`，提前摘除会使父进程找不到僵尸子进程。
- 不得释放 `kstack`/PCB，否则父进程回收时会重复释放。

## do_yield
**Pre-Condition**:
- `current` 存在，可能正在运行，也可能刚被唤醒。

**Post-Condition**:
- `current->need_resched = 1`，返回 0。
- 不改变 `current->state`，不直接调用 `schedule()`；真正的切换发生在 trap 返回用户态前或调度点。

  **Case 1（正常让出）**:
  - 本次系统调用返回后，调度点看到 `need_resched` 并触发重新调度。

**Requirements**:
- 语义必须与 `need_resched` 的既有约定一致：该标志是「请求调度」，不是「立即切换」。
- 不得把当前进程置为 `PROC_SLEEPING` 或修改 `wait_state`，否则会让本可运行的进程失去被调度的机会。

## do_kill
**Pre-Condition**:
- `pid` 可能对应一个存在或不存在的进程。

**Post-Condition**:
- 找到目标且其未处于 `PF_EXITING`：
  - 置 `PF_EXITING`；
  - 若目标正在可被打断的等待中（`wait_state & WT_INTERRUPTED`），立即 `wakeup_proc` 唤醒它；
  - 返回 0。
- 目标已经处于 `PF_EXITING`：返回 `-E_KILLED`。
- 找不到目标：返回 `-E_INVAL`。
- 本函数不直接调用 `do_exit`；目标进程会在下次从内核返回用户态时（trap 末尾检查 `PF_EXITING`）或从 `do_wait` 醒来后自行进入退出流程。

  **Case 1（目标存在且未退出）**:
  - 打上退出标记并视等待状态决定是否唤醒。

  **Case 2（目标已在退出中）**:
  - 返回 `-E_KILLED`，不重复置位。

  **Case 3（目标不存在）**:
  - 返回 `-E_INVAL`。

**Requirements**:
- 对 `flags` 的置位与对 `wait_state` 的判断/唤醒必须保证原子性；至少在临界区内完成「检查是否已退出 + 置位」。
- 不得把 `do_kill` 实现成「同步杀死」；它只表达退出意图，最终退出由目标进程自己完成。
- 唤醒条件必须使用 `WT_INTERRUPTED` 语义，避免把不可打断的等待误唤醒。

**Requirements（模块级）**:
- 用户侧语义：`exit` 结束当前进程且不返回；`yield` 让出 CPU 后仍可再次运行；`kill` 让目标进程在合适时机结束。
- 内核侧闭环：`do_exit` 僵尸化 → 父进程 `do_wait` 回收；`do_yield` 置 `need_resched` → 调度器切换；`do_kill` 置 `PF_EXITING` → trap 返回或 `do_wait` 醒来时退出。
- 状态机一致性：退出、唤醒、等待、重新调度四类动作必须与 `do_wait`、调度器、trap 返回路径完全匹配，不能出现僵尸无人回收或父进程永久睡眠。
- 关键约束应能对应到可观察结果：`make grade` 中 exit/wait/yield/kill 相关用例通过；父进程能等到子进程退出码；被 kill 的进程能结束且不破坏其他进程。
````
