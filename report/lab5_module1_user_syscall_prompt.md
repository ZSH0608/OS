# Lab5 功能模块一提示词：用户态系统调用功能

依据实验指导书：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块一](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_2_1_exercises.html)
- [系统调用实现](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_3_3_syscall.html)

````markdown
[PROMPT]
**任务**：修改 `kern/trap/trap.c` 与 `kern/syscall/syscall.c`（如声明需同步则同时修改对应头文件），完成「用户态系统调用」功能模块。

本模块负责把用户态通过 `ecall` 发起的请求完整接入内核，再把内核处理结果写回用户态可见寄存器，形成
「用户库封装 → 异常入口 → 系统调用分发 → 内核语义落地 → 异常返回」闭环。

- `exception_handler`：仅在本模块范围内关注 `CAUSE_USER_ECALL`，把用户态系统调用异常转交给 `syscall`，并保证返回后不会重复执行同一条 `ecall`。
- `syscall`：从当前进程 `trapframe` 取出系统调用号与参数，完成边界检查与分发，并把返回值写回用户可见返回寄存器。
- 各 `sys_*`：把统一编号的系统调用请求转换成具体内核语义（退出、复制、等待、程序替换、让出 CPU、终止进程、取 pid、向控制台输出字符、查看页表），真正的进程管理/地址空间工作交给已有或后续模块提供的 `do_*` 等接口。

本模块不负责：`trapentry.S` 的 SAVE_ALL/RESTORE_ALL、用户库封装、以及 `do_exit`/`do_fork`/`do_wait`/`do_execve`/`do_yield`/`do_kill` 等进程管理函数本体（可调用，不可在本任务中改写其实现约定）。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在标记为「lab5」/「YOUR CODE」的占位位置补全。
- 不得改动 `struct trapframe`、`struct pushregs`、`struct proc_struct` 的字段定义。
- 系统调用编号与参数位置必须与 `libs/unistd.h`、`user/libs/syscall.c` 的用户态约定保持一致。
- 不得引入与本模块无关的功能。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准；宏名、字段名、函数签名必须与工程一致，不得凭记忆改写。

[RELY]
// 系统调用号（与用户态封装一致）
#define SYS_exit            1
#define SYS_fork            2
#define SYS_wait            3
#define SYS_exec            4
#define SYS_yield           10
#define SYS_kill            12
#define SYS_getpid          18
#define SYS_putc            30
#define SYS_pgdir           31

// 异常原因
#define CAUSE_USER_ECALL    0x8

// 关键结构（字段名以工程为准）
struct pushregs {
    ...; uintptr_t a0, a1, a2, a3, a4, a5, ...;
};
struct trapframe {
    struct pushregs gpr;
    uintptr_t status;   // sstatus
    uintptr_t epc;      // sepc
    uintptr_t tval;      // stval
    uintptr_t cause;    // scause
};
extern struct proc_struct *current;   // current->tf 指向当前 trapframe

// 用户态约定（user/libs/syscall.c）
// ecall 前：a0=系统调用号，a1~a5=最多 5 个参数
// ecall 后：a0=返回值

// 可调用的内核接口（本模块只做转接，不重写其语义）
int do_exit(int error_code);
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
int do_wait(int pid, int *code_store);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
int do_yield(void);
int do_kill(int pid);
void cputchar(int c);
void print_pgdir(void);
void print_trapframe(struct trapframe *tf);
bool user_mem_check(struct mm_struct *mm, uintptr_t addr, size_t len, uint32_t write);

[GUARANTEE]
必须实现或完善的主要接口：
```c
void exception_handler(struct trapframe *tf);          // kern/trap/trap.c
void syscall(void);                                    // kern/syscall/syscall.c
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
```

你可以根据需要添加：
- static 辅助函数（仅本模块内部使用）
- 系统调用分发表及其边界常量
- 模块内部宏定义

不得新增改变公开 ABI 的接口；不得修改用户态 `unistd.h` / `user/libs/syscall.c` 的编号与传参约定。

[SPECIFICATION]
## exception_handler
**Pre-Condition**:
- `tf` 指向当前异常保存的合法 trapframe；`tf->cause` 已反映本次异常原因。
- 其他异常类型可保留原有处理逻辑；本规格只约束 `CAUSE_USER_ECALL` 路径。

**Post-Condition**:
- 当 `tf->cause == CAUSE_USER_ECALL` 时：已把该异常转交给系统调用处理，且异常返回后不会再次执行同一条 `ecall`。
- 非本模块关注的异常路径不得被破坏。

  **Case 1（用户态系统调用）**:
  - 触发条件：`tf->cause == CAUSE_USER_ECALL`。
  - 行为：把 `tf->epc` 前移到下一条指令（覆盖完整 `ecall` 指令长度），然后进入 `syscall` 完成分发与结果写回。
  - 最终状态：返回用户态后从 `ecall` 的下一条指令继续执行；用户程序能从约定返回寄存器读到系统调用结果。

  **Case 2（其他异常）**:
  - 触发条件：非 `CAUSE_USER_ECALL`。
  - 行为：保持原有异常处理语义，不把它们误当作系统调用分发。

**Requirements**:
- 只完善用户态系统调用接入，不借机重写整套异常框架。
- `epc` 前移必须发生在真正返回用户态之前，否则会重复陷入同一条 `ecall`。

## syscall
**Pre-Condition**:
- `current` 与 `current->tf` 有效；`current->tf` 中已保存用户态发起系统调用时的寄存器快照。
- 用户态约定：`a0` 为系统调用号，`a1`~`a5` 为参数。

**Post-Condition**:
- 合法系统调用：已按编号分发到对应 `sys_*`，并把其返回值写入用户可见返回寄存器（`current->tf->gpr.a0`）。
- 非法/未实现编号：不得当作有效请求执行；必须把返回寄存器置为 `-E_INVAL`（可打印提示，但不得 panic），且不破坏当前进程控制块与地址空间一致性。

  **Case 1（合法编号且已实现）**:
  - 从 trapframe 取出编号与参数，调用对应处理函数，把返回值写回 `a0`。

  **Case 2（编号越界或分发表项为空/未实现）**:
  - 不执行任何进程状态变更；把 `tf->gpr.a0` 置为 `-E_INVAL` 后返回（可打印提示，但不得 panic，以便 `test_lab5_syscall` 可观察返回值）。

**Requirements**:
- 分发表边界必须正确：不得把非法编号映射到任意函数指针。
- 参数提取顺序/位置必须与用户态封装一致，不能自行重排。
- 本函数只做分发与结果写回，不直接实现进程管理语义。

## sys_exit
**Pre-Condition**: `arg[]` 来自用户态参数寄存器；`arg[0]` 为退出码。
**Post-Condition**: 已把请求转交给进程退出入口 `do_exit`；成功路径下当前用户进程不再回到用户态继续执行原指令流。
**Requirements**: 本函数只做语义转接，不在此处重复实现退出资源回收细节。

## sys_fork
**Pre-Condition**: 当前进程 trapframe 已保存；进程复制所需内核接口可用。
**Post-Condition**: 已转交 `do_fork`；对外语义保持“父进程得到子进程 pid，子进程从 0 返回”的约定由后续 trapframe/上下文路径保证，本函数负责把内核结果正确返回给分发层。
**Requirements**: 不在本函数内手写页表复制或进程树挂接；这些属于进程复制模块。

## sys_wait
**Pre-Condition**: `arg[0]` 为等待目标 pid，`arg[1]` 为用户态退出码存储指针（可为 NULL）。
**Post-Condition**:
- 若提供用户指针，必须先结合 `user_mem_check` 与当前进程地址空间判定其可写合法性；非法则返回错误，且不进入等待逻辑。
- 合法时转交 `do_wait`，并把其返回值交给分发层写回。

  **Case 1**: `code_store == NULL` → 允许直接转交等待逻辑。
  **Case 2**: `code_store != NULL` 且用户内存检查失败 → 返回错误，不修改目标用户内存。
  **Case 3**: 用户内存检查通过 → 转交 `do_wait`。

**Requirements**: 绝不直接信任用户指针；检查失败时不能留下半更新状态。

## sys_exec
**Pre-Condition**: `arg[]` 按用户态/内核约定携带程序名、长度及二进制映像信息。
**Post-Condition**:
- 涉及用户指针的参数必须先做合法性检查；非法则返回错误且不替换当前进程映像。
- 合法时转交 `do_execve`；成功后当前进程应表现为执行新程序映像（由 `do_execve`/加载路径保证），本函数负责正确返回其结果。

**Requirements**: 本模块只完成参数校验与调用转接，不在此实现 ELF 装载与地址空间重建。

## sys_yield
**Pre-Condition**: 当前进程处于可被调度的内核处理路径中。
**Post-Condition**: 已转交 `do_yield`，使当前进程具备“需要重新调度”的内核语义；返回值按 `do_yield` 约定写回。

## sys_kill
**Pre-Condition**: `arg[0]` 为目标 pid。
**Post-Condition**: 已转交 `do_kill`；目标不存在等错误由 `do_kill` 返回，本函数原样传递。

## sys_getpid
**Pre-Condition**: `current` 有效。
**Post-Condition**: 返回当前进程 pid，且不改变进程状态、地址空间或进程树关系。

## sys_putc
**Pre-Condition**: `arg[0]` 为待输出字符。
**Post-Condition**: 已通过内核控制台输出接口（如 `cputchar`）输出该字符；返回约定一致的成功值，且不绕过内核直接操作 SBI/设备。

## sys_pgdir
**Pre-Condition**: 当前进程页表可被内核安全遍历打印。
**Post-Condition**: 已调用页表打印接口（如 `print_pgdir`）输出当前页表信息；不修改页表内容与进程状态。

**Requirements（模块级）**:
- 系统调用编号、参数寄存器位置、返回值寄存器位置必须与用户态库一致，保证 `exit`/`fork`/`wait`/`waitpid`/`exec`/`yield`/`kill`/`getpid`/`cprintf`(经 `putc`) 等用户接口可直接使用。
- 凡改变进程状态、进程树或页表的真实工作都在 `do_*` 中完成；本模块必须保证“返回值已写回”与“内核语义入口已被正确调用”二者一致，避免只写返回值却未进入对应内核处理。
- 每条关键需求都应能通过用户程序（如 fork/wait/exit/yield/putc 相关测试）或内核断言观察验证。
````
