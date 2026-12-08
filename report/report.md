# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 5: 用户程序 |
| **小组成员** | 2413157-张书晗、2412888-刚栋冰、2411514-蒲富坤 |
| **完成日期** | 2026-12-02 |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2413157-张书晗 | 功能模块一（系统调用）、功能模块二（首个用户进程） |
| 2412888-刚栋冰 | 功能模块三（复制用户进程）、功能模块四（其余系统调用） |
| 2411514-蒲富坤 | Challenge（Copy-on-Write 写时复制） |

实验报告如何分工？

---

## 一、实验目的

<!-- 说明本次实验的主要目标和预期成果 -->

本实验的主要目的是：

1. 目的1：理解用户态进程如何通过系统调用进入内核
2. 目的2：掌握进程创建、执行、退出的完整生命周期
3. 目的3：学习使用 AI 辅助开发操作系统核心功能

---

## 二、实验环境



| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2413157-张书晗 | Codex（Cursor插件），Claude Code（终端 Agent） | gpt-6 Astra, Claude Fable 5.1 | |
| 2411514-蒲富坤 | Claude Code（终端 Agent）, Codex（VS Code插件） | gpt-6 Astra, deepseek-v4-pro | |
| 2412888-刚栋冰 | Claude Code（终端 Agent）, Codex（VS Code插件） | gpt-6 Astra, Claude Fable 5.1 | |

构建环境：交叉工具链 `riscv64-unknown-elf-*`（10.2.0，GNU as 2.47）、模拟器 `qemu-system-riscv64`（10.2），均在 WSL 中运行。

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

本章围绕**用户进程管理**展开，核心主线是：在已有的内核线程、页表、中断和调度基础上，建立用户态与内核态的边界，让用户程序真正运行在 ucore 之上，并用 `fork`/`exec`/`exit`/`wait`/`kill` 闭合进程的完整生命周期。

整个实验要解决的问题可以拆成四层：

1. **用户态如何请求内核服务**：用户程序执行 `ecall`，硬件以 `CAUSE_USER_ECALL` 陷入 S 态；`exception_handler` 前移 `epc` 后调用 `syscall()`，按 `a0` 的调用号查表分发到 `sys_*`，再转交 `do_*` 完成实际语义，最后把返回值写回 `tf->gpr.a0`。这是用户态与内核态之间唯一的受控通道。
2. **第一个用户进程如何产生**：`proc_init` 创建 `initproc`，`init_main` 再创建 `user_main`；`user_main` 通过 `kernel_execve`（`ebreak` + `a7=10` 约定）走 trap 返回路径，`do_execve`/`load_icode` 构造新的 mm、页目录、用户栈和 trapframe，最终 `sret` 进入 U 态执行用户程序。
3. **多个用户进程如何并存**：`do_fork` 为子进程分配 PCB 与内核栈，`copy_mm`/`dup_mmap`/`copy_range` 按 vma 与页粒度复制父进程的地址空间，使父子虚拟地址相同但物理页独立，修改互不影响。
4. **进程如何结束与回收**：`do_exit` 释放地址空间、僵尸化并记录退出码，唤醒父进程并把子进程过继给 `initproc`；`do_wait` 找到僵尸后摘链并释放内核栈/PCB；`do_yield` 置 `need_resched`，`do_kill` 置 `PF_EXITING`，由 trap 返回路径和调度器在安全点完成抢占与退出。

最后，Challenge 在模块三的复制链上引入**写时复制（COW）**：`copy_range` 对可写页改为共享并打 `PTE_COW`，`do_pgfault` 在真正写入时再复制页面，在不改变 fork 用户语义的前提下减少物理页复制。

整条主线可以用一条执行链概括：

```text
U 态 ecall → trap → syscall 分发 → do_* → 返回 a0 → sret 回 U 态
                    │
                    ├─ fork: do_fork → copy_mm → dup_mmap → copy_range（COW 时 + do_pgfault）
                    ├─ exec: do_execve → load_icode → 改写 trapframe → sret 进 U 态
                    └─ exit: do_exit → 僵尸化 → 父进程 do_wait 回收
```

可观察的验收结果对应到：`[Test Process Create]`/`[Test Syscall]`/`[Test Process Control]` 三个注入测试 PASS，`make qemu` 能看到 `exit pass.` 与 `init check memory pass.`，`make grade` 全部用户程序通过。

### 2.2 功能的逐步实现

本章按**依赖关系**分五个阶段推进，每一步都建立在前一步已经可运行、可验证的基础上：

1. **先实现用户态系统调用（模块一）**
   为什么先做：`ecall → exception_handler → syscall` 是用户程序进入内核的唯一入口。没有这条通道，后续的 `fork`/`exec`/`exit` 即使在内核里实现了，用户程序也无法调用。先做它还能让 `[Test Syscall]` 独立验证 `epc` 前进、调用号分发和非法编号返回 `-E_INVAL` 的约定。

2. **接着创建并加载第一个用户进程（模块二）**
   为什么接着做：系统调用通道就绪后，才能让 `user_main` 通过 `exec` 装载 ELF。本阶段打通 `proc_init → init_main → user_main → kernel_execve → do_execve → load_icode → sret`，第一次真正从 S 态进入 U 态。只有第一个用户程序能跑起来，后续的 fork、wait、exit 才有真实的执行主体。

3. **然后实现用户进程复制（模块三）**
   为什么然后做：第一个用户进程运行后，才能用 `fork` 验证“复制”这条最复杂的路径——PCB、内核栈、trapframe、mm、页目录、vma、物理页都要正确复制，并且父子地址空间独立。`do_fork → copy_mm → dup_mmap → copy_range` 的顺序也体现了从进程级到 vma 级再到页级的逐层分解。

4. **最后补齐其余系统调用（模块四）**
   为什么最后做：有了多个进程之后，必须有退出、等待和杀死机制，否则进程只生不死，僵尸和内核栈/PCB 会持续泄漏。`do_exit` 僵尸化、`do_wait` 回收、`do_yield` 让出、`do_kill` 置退出意图，再与 trap 返回路径、调度器、`PF_EXITING` 状态机配合，才能形成“创建 → 运行 → 退出 → 回收”的闭环。`init_main` 最后的进程表断言和 `init check memory pass.` 就是对这个闭环的验证。

5. **最后在复制链上完成 COW Challenge**
   为什么放在最后：COW 是对模块三 `copy_range`/`dup_mmap` 的优化，必须建立在“普通 fork 已经正确”的前提上。它把“复制所有页”改为“共享可写页 + 写时缺页复制”，并新增 `do_pgfault` 与 `SYS_getcow` 测试入口；改造后必须保证 `make grade` 不回归，因此适合作为收尾阶段。

这个顺序本质上是**依赖驱动**的：系统调用 → 第一个用户进程 → 进程复制 → 生命周期闭环 → 复制优化。每一步都有对应的注入测试或用户程序可观察结果，出现问题时也能快速定位到当前阶段的边界。

---

## 四、实验内容与实现


### 功能模块一：用户态系统调用功能

**负责人：** 2413157-张书晗

#### 模块功能描述

**需要实现/修改的函数：**

```c
void exception_handler(struct trapframe *tf);   // kern/trap/trap.c
void syscall(void);                             // kern/syscall/syscall.c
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

**功能说明：**

- 作用：把用户态经 `ecall` 发起的请求接入内核，再把内核结果写回用户可见返回寄存器，形成「用户库封装 → 异常入口 → 系统调用分发 → `do_*` 语义落地 → 异常返回」闭环。
- 主要场景：识别 `CAUSE_USER_ECALL` 并前移 `epc`；按 `a0` 编号分发到 `sys_*`；非法编号返回 `-E_INVAL`；合法调用把返回值写回 `tf->gpr.a0`。
- 与其他模块关系：依赖 lab2/lab3/lab4 的页表、trap、进程基础，以及后续模块提供的 `do_exit`/`do_fork`/`do_wait`/`do_execve`/`do_yield`/`do_kill`；本模块只做转接，不重写进程管理语义。工程底本为 `/Volumes/T7/lab5_new`，并已把 lab2/lab3/lab4 代码填回标注位置，同时将 `RESTORE_ALL` 扩充为用户态/内核态双向恢复。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词（完整版另存为 `lab5_module1_user_syscall_prompt.md`）：

````markdown
[PROMPT]
**任务**：修改 `kern/trap/trap.c` 与 `kern/syscall/syscall.c`，完成「用户态系统调用」功能模块。
本模块负责：`exception_handler` 识别 `CAUSE_USER_ECALL` 并转交 `syscall`；`syscall` 从 `current->tf` 取编号/参数并分发；各 `sys_*` 转接到对应 `do_*`/输出接口。不负责 `trapentry.S`、用户库封装，以及 `do_*` 本体实现。

**操作要求**：必须修改真实文件；只在「lab5」/「YOUR CODE」占位补全；不得改 trapframe/pushregs/proc_struct 字段；编号与传参必须与 `libs/unistd.h`、`user/libs/syscall.c` 一致。

**输出要求**：直接文件操作；以工程真实代码及下列 [RELY]/[GUARANTEE]/[SPECIFICATION] 为准。

[RELY]
SYS_exit=1, SYS_fork=2, SYS_wait=3, SYS_exec=4, SYS_yield=10, SYS_kill=12, SYS_getpid=18, SYS_putc=30, SYS_pgdir=31
CAUSE_USER_ECALL=0x8
struct trapframe { gpr(a0..a5..), status, epc, tval, cause; }
extern struct proc_struct *current;  // current->tf
用户态约定：a0=调用号，a1~a5=参数；返回后 a0=返回值
可调用：do_exit/do_fork/do_wait/do_execve/do_yield/do_kill、cputchar、print_pgdir、print_trapframe、user_mem_check

[GUARANTEE]
void exception_handler(struct trapframe *tf);
void syscall(void);
static int sys_exit/sys_fork/sys_wait/sys_exec/sys_yield/sys_kill/sys_getpid/sys_putc/sys_pgdir(uint64_t arg[]);

[SPECIFICATION]
## exception_handler
Pre: tf 合法。Post: CAUSE_USER_ECALL 时 epc 前移完整 ecall 长度并进入 syscall；其他异常保持原语义。
Case1 用户 ecall：epc+=4 后 syscall()。Case2 其他：不误分发。

## syscall
Pre: current/current->tf 有效；a0 为编号，a1~a5 为参数。
Post: 合法编号分发并把返回值写回 tf->gpr.a0；非法/未实现编号不得执行有效处理，必须把 a0 置为 -E_INVAL（可打印提示，但不得 panic 导致单元测试中断）。
Case1 合法：取参调用 sys_*，写回 a0。Case2 非法：a0=-E_INVAL 后返回。

## sys_*
sys_exit/fork/wait/exec/yield/kill 转交对应 do_*；sys_getpid 返回 current->pid；sys_putc 调 cputchar；sys_pgdir 调 print_pgdir。涉及用户指针时由 do_* / user_mem_check 保证合法性。
````

#### 实现迭代过程

本模块的实现经历了 2 次迭代，过程如下：

---

##### 第一次迭代

**遇到的问题：**
- 问题1：按经典 ucore 写法，非法系统调用会 `print_trapframe` 后 `panic`。但 `test_lab5_syscall` 在第二次调用时把 `a0` 设为 `0`，断言返回值必须是 `-E_INVAL`；若 panic，注入测试无法 PASS。
- 问题2：`[RELY]` 初稿把 trapframe 故障地址字段写成了 `badvaddr`，而 lab5 骨架实际字段名为 `tval`，虽本模块不直接读写该字段，但会造成上下文与工程不一致。

**问题解决策略：**
- 针对问题1：在 `[SPECIFICATION]` 的 `syscall` Case2 中明确「非法编号写回 `-E_INVAL`，不 panic」；实现改为打印提示后 `tf->gpr.a0 = -E_INVAL`。
- 针对问题2：对照 `kern/trap/trap.h` 把字段名改为 `tval`，并强调以工程真实定义为准。

**本轮结果：**
- `exception_handler` 对 `CAUSE_USER_ECALL` 执行 `epc += 4` 后调用 `syscall`
- `SYS_getpid` 返回 `current->pid`
- 非法编号路径与 `test_lab5_syscall` 断言尚未对齐（第一次按 panic 语义生成）

---

##### 第二次迭代

**遇到的问题：**
- 无新增功能性问题；主要是把非法编号语义与注入测试对齐，并补齐 `sys_pgdir → print_pgdir`（骨架声明了 `print_pgdir` 但未定义）。

**问题解决策略：**
- 按更新后的提示词重写 `syscall()` 非法分支；在 `pmm.c` 补 `print_pgdir` 供 `sys_pgdir` 使用。
- 同步完成 lab2/lab3/lab4 依赖填充与双向 `RESTORE_ALL`，保证模块一可在完整用户进程链路上被真实用户程序触发验证。

**最终结果：**

经过 2 次迭代，该模块最终：
- `[Test Syscall] PASS`（`epc` 从 `0x1000` 变为 `0x1004`，`getpid` 正确，非法编号返回 `-E_INVAL`）
- `make qemu` 能跑通默认 `exit` 用户程序（fork/wait/exit/putc 链路）
- `make grade` 总分 130/130（课程交叉工具链 `riscv64-unknown-elf-gcc 10.2.0` 下全部用例通过）

**关键改进点总结：**
1. 在 `[SPECIFICATION]` 中把非法系统调用从“可 panic”收紧为“必须返回 `-E_INVAL`”，与 `test_lab5_syscall` 对齐。
2. 明确 `epc += 4` 是可验证硬约束，避免重复执行同一条 `ecall`。
3. `[RELY]` 与工程字段名保持一致（`tval`、系统调用号、`current->tf` 传参约定）。

---

### 功能模块二：创建加载第一个用户进程功能

**负责人：** 2413157-张书晗

#### 模块功能描述

**需要实现/修改的函数：**

```c
static struct proc_struct *alloc_proc(void);                                      // kern/process/proc.c
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);          // kern/process/proc.c
static int init_main(void *arg);                                                 // kern/process/proc.c
static int user_main(void *arg);                                                 // kern/process/proc.c
static int kernel_execve(const char *name, unsigned char *binary, size_t size); // kern/process/proc.c
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);// kern/process/proc.c
static int load_icode(unsigned char *binary, size_t size);                       // kern/process/proc.c
int do_wait(int pid, int *code_store);                                           // kern/process/proc.c
```

**功能说明：**

- 作用：把系统从「只有内核线程」推进到「第一个用户程序真正开始执行」。
- 启动链：`proc_init` → `init_main` 创建 `user_main` 并用 `do_wait` 收束 → `user_main` 调 `kernel_execve` → `do_execve`/`load_icode` 装载 ELF 并配置 trapframe → 经 trap 返回路径 `sret` 进入 U 态。
- 关键约束：`kernel_execve` 不能只调用 `do_execve`；`load_icode` 必须正确设置入口、`USTACKTOP` 与清 `SSTATUS_SPP`；`do_wait` 必须与僵尸回收状态机一致。
- 与其他模块关系：依赖模块一的系统调用分发（`SYS_exec`/`ebreak` 路径）与 lab4 进程基础；为模块三的用户进程复制、模块四的退出控制提供可运行的第一个用户进程。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词（完整版另存为 `lab5_module2_first_user_proc_prompt.md`）：

````markdown
[PROMPT]
**任务**：修改 `kern/process/proc.c`，完成「创建加载第一个用户进程」功能模块。
启动链：init_main 创建 user_main 并 do_wait 收束；user_main 调 kernel_execve；
kernel_execve 必须进入 trap 返回路径；do_execve 先回收旧 mm 再装载；
load_icode 配置 ELF/用户栈/trapframe（epc、USTACKTOP、清 SPP）。

**操作要求**：必须修改真实文件；只在 lab5/YOUR CODE 占位补全；字段名以工程为准（pgdir/lsatp/boot_pgdir_va）。

[RELY]
proc_struct{pgdir, exit_code, wait_state, cptr/yptr/optr, ...}
USTACKTOP/USTACKSIZE, VM_*/PTE_USER, elfhdr/proghdr, SSTATUS_SPP/SPIE
mm_create/mm_map/exit_mmap/setup_pgdir/pgdir_alloc_page/lsatp/KERNEL_EXECVE*

[GUARANTEE]
alloc_proc / kernel_thread / init_main / user_main /
kernel_execve / do_execve / load_icode / do_wait

[SPECIFICATION]
## kernel_execve：不能只调 do_execve；必须走 trap 返回路径使 sret 进 U 态
## load_icode：epc=e_entry，sp=USTACKTOP，status 清 SPP；非法 ELF 返回 -E_INVAL_ELF
## do_execve：先回收旧 mm，再 load_icode；用户指针先检查
## do_wait：僵尸回收返回 0；无子进程返回 -E_BAD_PROC；等待时 WT_CHILD 睡眠
## alloc_proc：补齐 exit_code/wait_state/cptr/yptr/optr 初值
````

#### 实现迭代过程

本模块的实现经历了 2 次迭代，过程如下：

---

##### 第一次迭代

按模块二提示词生成/核对 `alloc_proc`、`kernel_thread`、`init_main`、`user_main`、`kernel_execve`、`do_execve`、`load_icode`、`do_wait`。

**遇到的问题：**
- 问题1：若 `kernel_execve` 只写 `return do_execve(...)`，`make qemu` 能看到装载日志，但不会真正进入用户程序——执行流仍停在 S 态，缺少 trap 返回路径。
- 问题2：`load_icode` 若未清 `SSTATUS_SPP` 或未设置 `sp=USTACKTOP`/`epc=e_entry`，`sret` 后无法正确落到用户入口。
- 问题3：`alloc_proc` 若未初始化 `cptr/yptr/optr/wait_state`，后续 `do_wait`/`set_links` 与 `test_lab5_process_create` 会因脏值失败。

**问题解决策略：**
- 针对问题1：在提示词中明确「必须进入 trap 返回路径」；实现采用 `ebreak` + `a7=10` 约定走 `syscall→do_execve`，成功后由 `kernel_execve_ret` 切入 `__trapret`。
- 针对问题2：在 `load_icode` 规格中把 trapframe 三项写成可验证硬约束，并在注释中强调。
- 针对问题3：`alloc_proc` 补齐 lab5 新字段零初始化。

**本轮结果：**
- 编译通过；`kernel_execve: pid = 2, name = "exit".` 后能跑到 `exit pass.`
- `[Test Process Create] PASS`
- 标记归属曾把 `do_wait`/`kernel_execve`/`load_icode` 混在 function3/4 注释块中，需按练习模块边界整理

---

##### 第二次迭代

**遇到的问题：**
- 问题1：按 exercises 的模块划分，`load_icode`/`do_execve`/`do_wait`/`kernel_execve` 属于功能模块二，但代码注释曾落在 function3/4 区块，不利于报告与批改对应。
- 问题2：`make grade` 偶发 `badsegment` 冷启动丢首行 `kernel_execve` 日志（重跑即过），与模块逻辑无关。

**问题解决策略：**
- 针对问题1：按提示词模块边界重排「开始改代码/改代码结束」与 `lab5 function2` 注释，补强中文注释，不改对外语义。
- 针对问题2：稳定重跑 `make grade` 确认；文档中记录偶发与 `divzero`(GCC16) 非内核逻辑问题。

**最终结果：**

经过 2 次迭代，该模块最终：
- `make qemu`：`kernel_execve(exit)` → 用户态运行 → `exit pass.` → `init check memory pass.`
- `[Test Process Create] PASS`；用户程序装载链路（hello/exit/yield/forktest 等）通过
- `make grade` **130/130**（课程交叉工具链 `riscv64-unknown-elf-gcc 10.2.0` 下全部用例通过，`divzero` 也执行了真正的除零）

**关键改进点总结：**
1. 提示词把「不能只调用 `do_execve`」写成硬约束，避免生成停在 S 态的伪实现。
2. `load_icode` 明确 trapframe 三项（入口/用户栈/`SPP=0`）为可验证条件。
3. `[RELY]` 对齐本工程 `pgdir`/`lsatp`/`boot_pgdir_va` 命名，避免经典 ucore 的 `cr3`/`lcr3` 误导。

---

### 功能模块三：复制用户进程功能

**负责人：** 2412888-刚栋冰

#### 模块功能描述

**需要实现/修改的函数：**

```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);              // kern/process/proc.c
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);                   // kern/process/proc.c
int dup_mmap(struct mm_struct *to, struct mm_struct *from);                           // kern/mm/vmm.c
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);   // kern/mm/pmm.c
```

**功能说明：**

- 作用：把父进程的执行环境完整复制为一个新的子进程，使子进程拥有独立的进程控制块、内核栈、trapframe 和用户地址空间映像，形成 `do_fork → copy_mm → dup_mmap → copy_range` 的复制链。
- `do_fork`：分配 PCB 与内核栈，设置 `parent = current`，按 `clone_flags` 共享或复制地址空间；`copy_thread` 布置首次调度即可运行的 trapframe/context；在关中断临界区内分配 pid、挂入 hash 表并用 `set_links` 接入 `proc_list` 与父子/兄弟链，最后 `wakeup_proc` 置为 `PROC_RUNNABLE` 后返回子进程 pid。
- `copy_mm`：内核线程（`current->mm == NULL`）直接返回；`CLONE_VM` 只增加 `mm_count` 并共享 mm；普通 fork 走 `mm_create → setup_pgdir → lock_mm(oldmm) → dup_mmap → unlock_mm(oldmm)`，成功后 `proc->pgdir = PADDR(mm->pgdir)`。
- `dup_mmap`：按 vma 粒度用 `vma_create` + `insert_vma_struct` 复制父进程全部合法区间，再对每个区间调用 `copy_range` 复制页内容。
- `copy_range`：按页粒度遍历，父进程未映射的页在子进程中保持未映射；有效页分配新物理页、整页 `memcpy`、按 `*ptep & PTE_USER` 建立新映射；无二级页表时跳到下一个 `PTSIZE` 边界；`page_insert` 失败时回滚新页。
- 与其他模块关系：依赖模块二创建的 `initproc/user_main` 执行环境与 lab2/lab4 的页表、mm/vma 基础；为模块四的退出、等待、杀死控制提供可复制、可调度的进程对象。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词（完整版另存为 `lab5_module3_copy_user_process_prompt.md`）：

````markdown
[PROMPT]
**任务**：修改 kern/process/proc.c、kern/mm/vmm.c 与 kern/mm/pmm.c，
完成「复制用户进程」功能模块：do_fork → copy_mm → dup_mmap → copy_range。

**操作要求**：必须修改真实文件；只在 lab5/YOUR CODE 占位补全；
不得改动 proc/mm/vma/trapframe 字段布局；进程树、hash、状态位、
页表、vma 链表的修改必须在临界区内完成；不得用“返回 0 假装成功”。

[RELY]
proc_struct{state,pid,kstack,parent,mm,context,tf,pgdir,flags,
            list_link,hash_link,exit_code,wait_state,cptr/yptr/optr}
mm_struct{mmap_list,mmap_cache,pgdir,map_count,mm_count,mm_lock}
vma_struct{vm_mm,vm_start,vm_end,vm_flags,list_link}
CLONE_VM / PF_EXITING / WT_CHILD；PGSIZE/PTSIZE/PTE_V/PTE_USER
本工程：proc->pgdir 为页目录物理地址，mm->pgdir 为虚拟地址，
proc_run 用 lsatp 切换，boot 页表为 boot_pgdir_va/boot_pgdir_pa。

[GUARANTEE]
int do_fork(...);
static int copy_mm(...);
int dup_mmap(...);
int copy_range(...);

[SPECIFICATION]
## do_fork
Pre: 进程数未达 MAX_PROCESS，current->wait_state == 0，tf 非空。
Post: 成功返回子 pid；子进程 parent/pid/kstack/mm 就绪，tf/context 可运行，
已入 hash 表与 proc_list，state = PROC_RUNNABLE。
Case1 普通 fork：独立 mm 与页目录，vma 与页内容全量复制。
Case2 内核线程：current->mm == NULL，不建立用户地址空间。
Case3 CLONE_VM：共享 mm，引用计数 +1，不复制页。
Case4 进程数达上限：返回 -E_NO_FREE_PROC，不分配资源。
Case5 任一步失败：按 页映射→页目录→mm→内核栈→PCB 逆序回收。
pid 分配、hash 挂入、进程树建立必须在同一关中断临界区内完成。

## copy_mm
Pre: proc 尚未设置 mm/pgdir。Post: 共享或复制完成，proc->pgdir = PADDR(mm->pgdir)。
失败返回负错误码并回收 mm/页目录/已复制页；dup_mmap 必须在 oldmm 的 mm_lock 内调用。

## dup_mmap
用 vma_create + insert_vma_struct 建立一一对应、有序不重叠的 vma 集合；
share = false；失败返回 -E_NO_MEM，由 copy_mm 统一回收。

## copy_range
对父进程每个有效 PTE：分配新页、整页复制、按相同用户权限映射到子进程；
未映射页保持未映射；无二级页表时跳到下一个 PTSIZE 边界；
page_insert 失败必须 free_page；保留 share 参数。
````

#### 实现迭代过程

本模块的实现经历了 2 次迭代，过程如下：

---

##### 第一次迭代

按提示词生成/核对 `do_fork`、`copy_mm`、`dup_mmap`、`copy_range`，主要问题集中在「地址空间怎么复制」和「失败怎么回滚」两个维度。

**遇到的问题：**
- 问题1：页目录字段的虚实地址容易混用。`mm->pgdir` 是 `setup_pgdir` 中 `page2kva` 得到的虚拟地址，而 `proc_run` 的 `lsatp` 需要物理地址；若直接把 `mm->pgdir` 赋给 `proc->pgdir`，切换页表后地址翻译错乱。
- 问题2：失败路径若不按分配逆序回收，会出现「页目录已释放但页表仍被遍历」或 mm 引用计数失衡。尤其 `dup_mmap` 中途失败时，必须由 `copy_mm` 统一执行 `exit_mmap → put_pgdir → mm_destroy`。
- 问题3：`dup_mmap` 若直接共享父进程的 `vma_struct` 或按正序插入，会破坏子进程 vma 链表的有序性；`copy_range` 若不处理父进程页表缺失，会在空页表上逐页空转。

**问题解决策略：**
- 针对问题1：明确 `copy_mm` 成功路径写 `proc->pgdir = PADDR(mm->pgdir)`，共享路径同样取 `PADDR`；trap 返回后用 `lsatp(next->pgdir)` 切换。
- 针对问题2：`do_fork` 的失败栈按 `copy_mm` 自身清理 mm、`do_fork` 回收 kstack/PCB 划分；`copy_mm` 内按 `exit_mmap → put_pgdir → mm_destroy` 逆序回滚。
- 针对问题3：`dup_mmap` 从父进程 vma 链表尾向前遍历，每项都用 `vma_create` 新建节点后 `insert_vma_struct`；`copy_range` 在 `get_pte(from, start, 0)` 为空时跳到下一个 `PTSIZE` 边界，并对 `page_insert` 失败 `free_page`。

**本轮结果：**
- `do_fork` 七步链路完整，子进程由 `copy_thread` 设置 `a0 = 0`、`context.ra = forkret`；
- pid 分配 + `hash_proc` + `set_links` 已在同一关中断临界区完成；
- `copy_range` 逐页复制并继承 `PTE_USER` 权限。

---

##### 第二次迭代

**遇到的问题：**
- 问题1：需要用真实用户程序验证「复制出来的子进程能独立运行、独立退出」，单靠内核线程链路不足以覆盖普通用户进程 fork。
- 问题2：需要确认失败路径不会留下半初始化进程——即 `copy_mm` 失败后 `proc->mm` 仍为空、没有已挂入 hash/proc_list 的对象。

**问题解决策略：**
- 针对问题1：用 `forktest`（连续 32 次 fork + 全部 wait）、`exit`（fork 后父等子、子退出码校验）、`spin`（fork 后 kill/wait）与 `badarg`（fork + 非法地址）覆盖普通用户进程复制路径；`test_lab5_process_create` 确认 `initproc` 由 `do_fork` 正确接入进程树。
- 针对问题2：`copy_mm` 只在所有复制步骤成功后设置 `proc->mm/pgdir` 并增加引用计数；失败时 `alloc_proc` 默认的 `pgdir = boot_pgdir_pa` 保持不变，`do_fork` 不会走到 pid/hash/set_links 阶段。

**最终结果：**

经过 2 次迭代，该模块最终：
- `[Test Process Create] PASS`：`idleproc`/`initproc` 的 pid、状态、父子关系与 `context` 均由 fork 链路正确建立
- `forktest` OK：32 个子进程全部创建、独立运行并退出，`wait` 收齐且无 “fork claimed to work”/“wait stopped early”
- `exit` / `spin` / `badarg` OK：fork 后父子独立调度、子进程退出码正确回传、`waitpid` 正常
- `make grade` **130/130**（课程交叉工具链 `riscv64-unknown-elf-gcc 10.2.0` 下全部用例通过，`divzero` 也执行了真正的除零）

**关键改进点总结：**
1. `[RELY]` 中明确 `proc->pgdir` 为物理地址、`mm->pgdir` 为虚拟地址、切换用 `lsatp`，避免照搬经典 ucore 的 `cr3`。
2. 失败路径按「页映射 → 页目录 → mm → 内核栈 → PCB」逆序回收，并由 `copy_mm` 与 `do_fork` 分工承担。
3. `dup_mmap` 新建 vma 而非共享节点，`copy_range` 继承源页权限、跳过缺失页表、失败回滚新页，保证父子地址空间真正隔离。

---

### 功能模块四：其余系统调用功能

**负责人：** 2412888-刚栋冰

#### 模块功能描述

**需要实现/修改的函数：**

```c
int do_exit(int error_code);   // kern/process/proc.c
int do_yield(void);            // kern/process/proc.c
int do_kill(int pid);          // kern/process/proc.c
```

**功能说明：**

- 作用：把用户态最常见的三类进程控制动作落到内核中——进程退出、主动让出 CPU 和终止指定进程，形成 `sys_exit → do_exit`、`sys_yield → do_yield`、`sys_kill → do_kill` 三条入口，并与 `do_wait`、调度器、`PF_EXITING` 状态机共同闭合进程生命周期。
- `do_exit`：先切回内核页表并释放当前进程不再需要的用户地址空间（`mm_count` 降到 0 才真正 `exit_mmap → put_pgdir → mm_destroy`），置 `PROC_ZOMBIE` 并记录 `exit_code`；唤醒以 `WT_CHILD` 等待的父进程；把所有子进程过继给 `initproc`（维护 `cptr/yptr/optr` 与 `parent`，僵尸子进程唤醒 `initproc`）；最后 `schedule()` 让出 CPU 且永不返回。内核栈与 PCB 留给父进程在 `do_wait` 中回收。
- `do_yield`：只把 `current->need_resched` 置 1 并返回 0，不改变进程状态、不直接调用 `schedule()`；真正的切换发生在 trap 返回用户态前或调度点。
- `do_kill`：只表达退出意图——目标存在且未处于 `PF_EXITING` 时置位，若 `wait_state & WT_INTERRUPTED` 则 `wakeup_proc` 唤醒；目标已在退出中返回 `-E_KILLED`，不存在返回 `-E_INVAL`；不直接调用 `do_exit`，目标进程会在 trap 返回或 `do_wait` 醒来时自行退出。
- 与其他模块关系：依赖模块一的 `sys_exit/sys_yield/sys_kill` 分发，以及模块二、模块三提供的 `do_wait` 与进程复制基础；为整个进程生命周期提供最后的退出、调度与清理闭环。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词（完整版另存为 `lab5_module4_other_syscalls_prompt.md`）：

````markdown
[PROMPT]
**任务**：修改 kern/process/proc.c，完成「其余系统调用」功能模块：
sys_exit → do_exit、sys_yield → do_yield、sys_kill → do_kill。

**操作要求**：必须修改真实文件；只在 lab5/YOUR CODE 占位补全；
不得让 idleproc/initproc 退出；do_exit 不得释放自己的内核栈与 PCB；
状态转换、家族链、hash 表、mm 引用计数的修改必须在临界区内完成；
不得用“直接返回成功”绕过资源回收或状态切换。

[RELY]
proc_struct{state,pid,kstack,parent,mm,context,tf,pgdir,flags,
            exit_code,wait_state,cptr/yptr/optr}
PF_EXITING / WT_CHILD / WT_INTERRUPTED；E_INVAL / E_KILLED
本工程：current->pgdir 为页目录物理地址，切换用 lsatp(boot_pgdir_pa)；
子进程僵尸回收在 do_wait 中完成。

[GUARANTEE]
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);

[SPECIFICATION]
## do_exit
Pre: current 不是 idleproc/initproc。Post: mm 非空时先 lsatp(boot_pgdir_pa)+flush_tlb，
再 mm_count_dec，降为 0 才 exit_mmap→put_pgdir→mm_destroy，并清空 mm/pgdir；
置 PROC_ZOMBIE、写 exit_code；父进程以 WT_CHILD 等待则唤醒；
子进程全部过继给 initproc，维护 cptr/yptr/optr/parent，僵尸子进程唤醒 initproc；
最后 schedule() 永不返回；不释放 kstack/PCB，不提前 unhash/remove_links。
Case idleproc/initproc 退出：panic。

## do_yield
Post: current->need_resched = 1，返回 0；不改 state、不直接 schedule。

## do_kill
目标存在且未退出：置 PF_EXITING，wait_state & WT_INTERRUPTED 时 wakeup_proc，返回 0；
已在退出中：返回 -E_KILLED；不存在：返回 -E_INVAL。
不得同步杀死，退出由目标进程在 trap 返回或 do_wait 醒来时完成。
````

#### 实现迭代过程

本模块的实现经历了 2 次迭代，过程如下：

---

##### 第一次迭代

按提示词生成/核对 `do_exit`、`do_yield`、`do_kill`，重点处理资源释放顺序、僵尸化与家族链维护。

**遇到的问题：**
- 问题1：`do_exit` 若先释放用户页表、后切回内核页表，释放过程仍在旧 `satp` 下访问，可能因页表已失效而出错；因此必须先把 `lsatp(boot_pgdir_pa)` + `flush_tlb()` 做完。
- 问题2：`do_exit` 不能提前 `unhash_proc`/`remove_links`，也不能释放自己的内核栈与 PCB——这些动作属于父进程的 `do_wait`；提前做会让父进程找不到僵尸子进程或重复释放。
- 问题3：`do_kill` 若实现成同步杀死（直接调用 `do_exit`），会破坏目标进程的运行上下文；正确语义是只置 `PF_EXITING`，由目标进程在 trap 返回用户态或 `do_wait` 醒来时自行退出。
- 问题4：`do_yield` 若直接调用 `schedule()` 或修改进程状态，会与 `need_resched` 的既有约定冲突，让本可运行的进程失去调度机会。

**问题解决策略：**
- 针对问题1、问题2：`do_exit` 先切内核页表，再按 `mm_count_dec` 结果决定是否 `exit_mmap → put_pgdir → mm_destroy`；随后置 `PROC_ZOMBIE`、写 `exit_code`，在关中断临界区内唤醒等待中的父进程，并把所有子进程按 `cptr/yptr/optr` 过继给 `initproc`；最后 `schedule()`，不释放自身 kstack/PCB。
- 针对问题3：`do_kill` 仅置 `PF_EXITING`，按 `wait_state & WT_INTERRUPTED` 决定是否 `wakeup_proc`，并返回 0/`-E_KILLED`/`-E_INVAL`。
- 针对问题4：`do_yield` 只置 `need_resched = 1`，不改变 `state/wait_state`。

**本轮结果：**
- `do_exit` 完成 mm 释放、僵尸化、父进程唤醒、子进程过继与调度闭环；
- `do_yield` 与调度点约定一致，`do_kill` 只表达退出意图。

---

##### 第二次迭代

**遇到的问题：**
- 问题1：需要确认 `do_exit` 产生的僵尸进程确实由父进程 `do_wait` 回收，而不是自己摘链或无人回收。
- 问题2：需要验证 `do_kill` 之后目标进程能在正确的时机退出，且不影响父进程的 `wait`。

**问题解决策略：**
- 针对问题1：与 `do_wait` 的 `unhash_proc → remove_links → put_kstack → kfree` 回收路径对齐；`do_exit` 只负责僵尸化与通知，不碰这些结构。
- 针对问题2：trap 返回用户态前检查 `current->flags & PF_EXITING` 并调用 `do_exit(-E_KILLED)`、检查 `need_resched` 后 `schedule()`；用 `spin`（fork 后 kill/wait）与 `exit`（退出码回传）验证。
- 同时确认 `do_yield` 后进程仍能继续运行（`yield` 用户程序）。

**最终结果：**

经过 2 次迭代，该模块最终：
- `[Test Process Control] PASS`：`do_yield` 置 `need_resched`、`do_kill(-1) == -E_INVAL`、`do_wait(-1) == -E_BAD_PROC`
- `yield` OK：主动让出 CPU 后进程还能继续运行
- `exit` OK：子进程退出码经 `waitpid` 正确回传，僵尸进程由父进程回收
- `spin` OK：fork 后 kill 子进程、wait 正常返回，被 kill 的进程能结束且不影响父进程
- `make grade` **130/130**（课程交叉工具链 `riscv64-unknown-elf-gcc 10.2.0` 下全部用例通过，`divzero` 也执行了真正的除零）

**关键改进点总结：**
1. `do_exit` 严格遵守「先切内核页表、再释放用户页表」「先处理 mm、再僵尸化、再唤醒父进程/过继子进程」的顺序。
2. 僵尸进程的摘链与资源回收统一交给父进程 `do_wait`，`do_exit` 不提前摘链、不释放 kstack/PCB。
3. `do_yield` 只置 `need_resched`、`do_kill` 只置 `PF_EXITING`，与调度点和 trap 返回路径的既有状态机保持一致。

---


### Challenge：实现 Copy-on-Write（COW）机制

**负责人：** 2411514-蒲富坤

#### 挑战要求回顾

1. 实现 COW 写时复制：fork 时父子共享物理页并置为只读，任一方首次写入时通过缺页异常复制页面，保证两个进程的修改互不可见。
2. 提供实现代码、测试用例、设计报告（含 COW 各状态转换，类似有限状态自动机）。
3. 参考 <https://dirtycow.ninja/> 分析能否在 ucore 的 COW 实现中模拟 Dirty COW 错误及解决方案。
4. 说明用户程序是何时被预先加载到内存中的，与常用操作系统的加载有何区别、原因是什么。

#### 一、COW 设计

经典 lab5 的 `copy_range` 在 fork 时是「整页 memcpy」的**立即复制**。COW 把它改成**惰性复制**：fork 时父子共享同一物理页、双方页表项都去掉写权限并打上一个软件标记位，谁先写谁再复制。

本实验基于已有的 `Page.ref` 引用计数、`page_insert/page_remove` 和 `PTE_SOFT` 软件位实现，共 5 处改动：

| 文件 | 改动 |
|------|------|
| `kern/mm/mmu.h` | 新增 `#define PTE_COW 0x100`（借用 `PTE_SOFT` 的 bit8 作 COW 标记） |
| `kern/mm/pmm.c` | `copy_range` 增加 `share` 分支：可写页去 `PTE_W` 加 `PTE_COW` 后父子共享同一物理页；只读页直接共享 |
| `kern/mm/vmm.c` | `dup_mmap` 把 `share` 改为 1；新增 `do_pgfault` 处理写缺页 |
| `kern/mm/vmm.h` | 声明 `do_pgfault(struct mm_struct*, uintptr_t, bool)` |
| `kern/trap/trap.c` | `exception_handler` 把三类 page fault 改走 `do_pgfault` |

核心思路：**只有「带 `PTE_COW` 标记的页 + 写缺页」才需要复制**，其余缺页（读只读页、写不可写页、未映射地址）一律按非法访问处理（lab5 尚无按需调页）。关键点：

- 父进程 PTE 必须**同步**去写、加 COW，否则父进程写不会触发缺页复制，父子仍会互相污染。
- 只读页（如代码段）直接共享、**不加** COW，否则用户对只读代码段的非法写会被误当成 COW 而放行。
- 缺页处理**不推进 sepc**，处理完由 trap 返回路径重新执行触发缺页的那条写指令。

#### 二、COW 页的状态机（FSM）

以「一个物理页 + 它在各进程中的 PTE」为观察对象，可归纳出 4 个状态：

```
                 fork (copy_range, share)            写缺页 & ref==1
   ┌──────────┐  ───────────────────────────► ┌──────────────┐  ───────────┐
   │ S0 独占可写│                              │ S2 独占只读   │ ◄───────────┘
   │ ref==1   │ ◄──────────────────────────── │ ref==1      │  写缺页 & ref==1
   │  W, 无COW│   写缺页 & ref==1             │ 无W, 有COW  │   (原地去COW补W)
   └──────────┘                              └──────────────┘
        ▲                                          ▲
        │ 写缺页 & ref>1（写者得到新页 S0，         │ 其它共享者退出
        │            旧页 ref--）                  │ (ref 从 >1 降到 1)
        │                                          │
        │                ┌──────────────┐           │
        └────────────────┤ S1 共享只读   ├───────────┘
                         │ ref>=2       │
   (ref==0 → 物理页释放) │ 无W, 有COW(多方)│── fork ──► S1
                         └──────────────┘
```

转移表：

| 当前状态 | 触发事件 | 动作 | 下一状态 |
|----------|----------|------|----------|
| S0 独占可写 | fork（`copy_range` share） | 父子 PTE 去 `PTE_W` 加 `PTE_COW`，`page->ref` 1→2 | S1 共享只读 |
| S1 共享只读 | 写缺页且 `ref>1` | 分配新页复制内容，写者映射新页(可写)，旧页 `ref--` | 写者→S0；旧页→`ref==1`?S2:S1 |
| S1/S2 只读 | 写缺页且 `ref==1` | 原地清 `PTE_COW`、补回 `PTE_W` | S0 |
| S1/S2 只读 | 进程退出 `exit_mmap` | `page_remove_pte` 使 `ref--` | `ref==1`→S2；`ref==0`→释放 |

「`ref==1` 快路径」（S2→S0）对应：共享者都已退出、只剩当前进程时，写共享页**无需复制**，直接原地恢复可写即可——这是 COW 相比立即复制的主要性能收益之一。

#### 三、实现代码（关键片段）

`kern/mm/pmm.c` 的 `copy_range` share 分支：

```c
if (share)
{
    // COW：父子共享同一物理页。可写页去写权限 + 打 COW 标记，
    // 只读页保持只读直接共享（不加 COW，避免写只读页被误当成 COW）。
    if (perm & PTE_W)
    {
        perm = (perm & ~PTE_W) | PTE_COW;
        *ptep = pte_create(page2ppn(page), PTE_V | perm); // 同步父 PTE
        tlb_invalidate(from, start);
    }
    if (page_insert(to, page, start, perm) != 0) // 子进程映射同一页，ref+1
        return -E_NO_MEM;
}
```

`kern/mm/vmm.c` 新增 `do_pgfault`：

```c
int do_pgfault(struct mm_struct *mm, uintptr_t addr, bool write)
{
    struct vma_struct *vma = find_vma(mm, addr);
    if (vma == NULL || vma->vm_start > addr)
        return -E_INVAL;

    pte_t *ptep = get_pte(mm->pgdir, addr, 0);
    if (ptep == NULL || !(*ptep & PTE_V))
        return -E_INVAL;

    if (write && (*ptep & PTE_COW))
    {
        pgfault_num++;
        struct Page *page = pte2page(*ptep);
        uint32_t perm = (*ptep & PTE_USER) | PTE_W;
        if (page_ref(page) > 1)
        {
            struct Page *npage = alloc_page();
            if (npage == NULL)
                return -E_NO_MEM;
            memcpy(page2kva(npage), page2kva(page), PGSIZE);
            if (page_insert(mm->pgdir, npage, addr, perm) != 0)
            {
                free_page(npage);
                return -E_NO_MEM;
            }
        }
        else
        {
            *ptep = pte_create(page2ppn(page), PTE_V | perm);
            tlb_invalidate(mm->pgdir, addr);
        }
        return 0;
    }
    return -E_INVAL;
}
```

`kern/trap/trap.c` 把 `CAUSE_FETCH/LOAD/STORE_PAGE_FAULT` 改走 `do_pgfault`（STORE 传 `write=1`，其余传 0），失败才 `fatal_fault`。

#### 附：最终提示词（prompt）

与各功能模块同一风格，用于迭代生成该 COW 实现的提示词：

```markdown
[PROMPT]
**任务**：在 lab5 基础上实现 Copy-on-Write（COW）challenge。
修改 kern/mm/mmu.h、pmm.c、vmm.c、vmm.h、kern/trap/trap.c，
新增 user/cowtest.c 测试，并补一个读 COW 计数的系统调用。

**操作要求**：必须修改真实文件；只在现有 lab5 代码上增量修改；
不得破坏 do_fork/copy_mm/dup_mmap/copy_range 的非 COW 语义；
父子 PTE 权限与 Page.ref 引用计数必须严格同步。

[RELY]
Page{ref}、page_ref/page_ref_inc/page_ref_dec、page_insert（内部新页 ref+1、
旧映射 page_remove_pte 使旧页 ref-1）、page_remove、pte2page/page2ppn/page2kva、
pte_create、get_pte、tlb_invalidate；PTE_V/R/W/X/U、PTE_SOFT（0x300）；
mm_struct/vma_struct、find_vma；CAUSE_STORE/LOAD/FETCH_PAGE_FAULT、tf->tval。

[GUARANTEE]
#define PTE_COW 0x100
int copy_range(pde_t*, pde_t*, uintptr_t, uintptr_t, bool share);
int do_pgfault(struct mm_struct*, uintptr_t addr, bool write);
void exception_handler(struct trapframe*);

[SPECIFICATION]
## copy_range(share=true)
Pre: 父页有效。Post: 可写页父子双方 PTE 均去 PTE_W 加 PTE_COW 且共享同一物理页、
ref 对应映射数；只读页直接共享不加 COW；page_insert 失败返回 -E_NO_MEM。

## do_pgfault
Pre: 用户态页异常，addr=stval。Post: 仅「write 且 PTE_COW」处理：
ref>1 分配新页整页复制并 page_insert（写权限），旧页由 page_insert 减 ref；
ref==1 原地清 COW 补 PTE_W；其余一律返回 -E_INVAL；不推进 sepc。
```

#### 四、测试用例与结果

新增用户程序 `user/cowtest.c`：全局可写变量 `cow_global`，fork 后子进程写它、父进程等待后校验自己的副本未被污染；再验证子进程退出后父进程写走 `ref==1` 快路径；最后用新增的 `SYS_getcow`（返回内核 `pgfault_num` 计数）断言 COW 确实**惰性**发生而非 fork 时全量复制。

```c
volatile int cow_global = 0xdeadbeef;
int main(void) {
    int before = getcow();
    int pid = fork();
    if (pid == 0) {            // 子进程写共享页
        cow_global = 0x11111111;
        exit(0);
    }
    waitpid(pid, NULL);
    assert(cow_global == 0xdeadbeef);   // 父进程副本未被污染
    cow_global = 0x22222222;            // ref==1 快路径
    assert(cow_global == 0x22222222);
    assert(getcow() > before);          // 证明 COW 真的被触发
    cprintf("cowtest pass.\n");
    return 0;
}
```

运行结果（`make build-cowtest && make qemu`，完整日志见 `images/cowtest.log`）：

```text
kernel_execve: pid = 2, name = "cowtest".
cowtest: before fork, cow = 0, cow_global = 0xdeadbeef
child: cow_global = 0x11111111
parent: cow_global = 0xdeadbeef (expect 0xdeadbeef)
parent: after exclusive write, cow_global = 0x22222222
cowtest: after, cow = 4 (before = 0)
cowtest pass.
all user-mode processes have quit.
init check memory pass.
```

三条结论都可从日志直接读出：隔离性（父进程仍为 `0xdeadbeef`）、`ref==1` 快路径（`0x22222222`）、惰性复制（COW 计数 0→4）。`init check memory pass.` 说明 COW 的引用计数与退出回收没有泄漏。

**回归验证**：COW 作用于所有 fork，因此重新跑 `make grade` 确认标准测试不回归，结果 **130/130**，与改造前完全一致（此前本机 GCC16 下 `divzero` 的优化问题，在课程交叉工具链下不再出现）。`forktest`（连续 32 次 fork/wait）、`exit`、`spin`、`badarg` 均 OK，说明共享页在频繁复制、退出、杀死等场景下引用计数正确。

#### 五、Dirty COW 参照分析

[Dirty COW](https://dirtycow.ninja/)（CVE-2016-5195）是 Linux 内核 COW 实现中的**竞态条件**漏洞：进程对只读文件映射的私有页发起写时，内核本应复制一份私有页再写；但 `get_user_pages`/`follow_page` 的「检查是否需 COW」与「真正映射写页」之间存在 **TOCTOU（检查-使用时间差）**窗口。另一个线程用 `madvise(MADV_DONTNEED)` 在该窗口内把 PTE 摘掉，写路径就绕过 COW、直接写进了共享的只读页，从而实现越权写任意只读文件（提权）。

**能否在 ucore lab5 中模拟？结论是：不能直接复现，但能提炼出可迁移的教训。**

1. lab5 缺少触发条件：没有文件映射 `mmap`、没有 `madvise`/`MADV_DONTNEED`、也没有 `/proc/self/mem` 这类写内存的旁路；用户态也未暴露 `SYS_clone`（`CLONE_VM` 路径在内核里存在但没有系统调用入口），因此不存在多线程共享同一 `mm` 的并发写。
2. lab5 的执行模型是单 CPU、非抢占的（仅时钟中断在 trap 返回前触发调度），`do_pgfault` 的一次页表遍历内没有并发打断点，天然规避了 TOCTOU。
3. **可迁移的教训**：我们的 `do_pgfault` 在「判断 `page_ref > 1` → 决定复制 → 分配新页」这段里读写了页表与引用计数，但**没有持 `mm->mm_lock`**。在单核单线程模型下安全，但一旦引入多核或共享 `mm` 的线程，就会复现 Dirty COW 同款问题——`ref` 判断与 `alloc_page/page_insert` 之间若被并发 `unmap` 或另一写者插入，可能出现 use-after-free 或写穿共享页。正确的加固方式是把这段决策放进 `mm_lock` 临界区（正如 `dup_mmap` 已经做的），这也正是 Dirty COW 之后 Linux 对 COW 路径加锁/复检的修复思路。

#### 六、用户程序是何时被预先加载到内存的？

lab5 的用户程序采用 **Link-in-Kernel（链接进内核）** 方式，而不是从磁盘文件加载：

1. 编译时 `user/exit.c` 等被 `user.ld` 链接成 `obj/__user_exit.out`，再经 `objcopy` 转成二进制片段，以符号 `_binary_obj___user_exit_out_start/_size` 的形式**直接嵌入内核镜像**（见 `proc.c` 的 `KERNEL_EXECVE` 宏）。
2. 内核镜像 `ucore.img` 在启动时由 QEMU/OpenSBI 一次性装入内存，这些用户程序二进制随之就位。
3. 运行时 `user_main → kernel_execve → do_execve → load_icode` 的「装载」，本质是从**内存里的 ELF 片段**解析段、建页表、复制内容，而不是从磁盘读文件。

与常用 OS 的区别：Linux 等系统的 `execve` 是从磁盘文件系统（页面缓存）读取 ELF、按需建立映射（demand paging），代码段还可以跨进程共享同一份页缓存。而 lab5 此时**还没有文件系统和磁盘驱动**（那是 lab8 的内容），为了能跑第一个用户程序，最简做法就是把程序二进制编进内核镜像。这也顺带回答了「第一个用户程序哪来的」这个鸡生蛋问题：它不依赖任何运行期 I/O，内核一启动就能把它解析出来。

#### 七、实现迭代过程

本 challenge 的实现经历了 2 次迭代：

**第一次迭代：** 按「去写 + COW 位 + 缺页复制」的朴素思路直接写，暴露两个问题：(1) 最初对所有共享页（含只读代码段）都打 `PTE_COW`，导致对只读代码页的非法写会被 `do_pgfault` 当成 COW 放行、反而分配可写页；(2) `do_pgfault` 用 `page_insert` 重映射后没有意识到它会自动回收旧映射并减引用计数，一度手动 `page_remove` 造成重复减计数。

**问题解决策略：** 针对 (1)，`copy_range` 只在 `perm & PTE_W` 时才去写打 COW，只读页直接共享；针对 (2)，梳理 `page_insert` 内部语义（新页 ref+1、旧映射 `page_remove_pte` 使旧页 ref-1），删除手动回收。

**最终结果：** 见上文测试日志，`cowtest pass.` 且 `make grade` 保持 130/130 不回归。关键改进点：① 只对可写页打 COW，避免把非法写误判为 COW；② `ref==1` 走原地快路径、`ref>1` 才真正复制；③ 依赖 `page_insert` 统一维护引用计数，避免手工增减出错。

## 五、测试与验证


本阶段覆盖功能模块一、功能模块二、功能模块三、功能模块四以及 COW Challenge 的编译、运行与评分验证。

**`make qemu`（默认用户程序 `exit`，验证模块二装载+首次进用户态）关键输出：**

```text
memory management: default_pmm_manager
check_alloc_page() succeeded!
check_pgdir() succeeded!
check_boot_pgdir() succeeded!
check_vma_struct() succeeded!
check_vmm() succeeded.
kernel_execve: pid = 2, name = "exit".
I am the parent. Forking the child...
I am parent, fork a child pid 3
I am the child.
waitpid 3 ok.
exit pass.
all user-mode processes have quit.
init check memory pass.
```

完整串口日志见 `images/qemu_module1.log` / `images/qemu_module2.log`。

**`make grade` 结果：**

- 注入单元测试：`[Test Process Create] PASS`（模块二）、`[Test Syscall] PASS`（模块一）、`[Test Process Control] PASS`
- 用户程序：`badsegment` / `softint` / `faultread` / `faultreadkernel` / `hello` / `testbss` / `pgdir` / `yield` / `badarg` / `exit` / `spin` / `forktest` 均为 OK
- 模块三/四专项：`forktest` 连续 32 次 fork/wait 验证 `do_fork → copy_mm → dup_mmap → copy_range` 复制链；`exit` 验证子进程退出码经 `waitpid` 回传与僵尸回收；`spin` 验证 fork 后 kill/wait 的退出意图状态机；`yield` 验证主动让出后仍可继续运行；`[Test Process Control] PASS` 覆盖 `do_yield`/`do_kill`/`do_wait` 约定
- `divzero` 执行了真正的除零指令，输出包含预期的 `value is -1.`，结果为 OK（此前在本机 GCC 16 下曾被优化为常量比较，改用课程交叉工具链 `riscv64-unknown-elf-gcc 10.2.0` 重新构建后不再出现）
- **Total Score: 130/130**

**测试截图（WSL + 课程交叉工具链 `make grade`，总分 130/130）：**

![make grade 结果](./images/make_grade.png)

**COW Challenge 验证：**

- `make build-cowtest && make qemu` 输出 `cowtest pass.`，隔离性、`ref==1` 快路径、惰性复制（COW 计数 0→4）三项断言全部通过，完整日志见 `images/cowtest.log`。
- 改造后 `make grade` 仍为 **130/130**，与改造前一致，证明 COW 未破坏任何标准功能。

---

## 六、实验总结与收获

### 对操作系统的理解

#### 1. 本实验知识点与 OS 原理的对应

本实验把 OS 原理中的进程管理、虚拟内存和系统调用从概念落到了可运行的 RISC-V 代码上。主要对应关系如下：

| 实验中的知识点 | 对应的 OS 原理 | 含义、关系与差异 |
|---|---|---|
| 特权级与 trap：U/S 态、`ecall`/`ebreak`、`stvec/sepc/scause/sstatus`、trapframe、`sscratch` 内核栈切换 | 中断/异常与系统调用机制 | 原理：CPU 用特权级隔离用户与内核，异常/中断保存现场后转入内核。实验实现了 U→S 的栈切换与最基本的时钟/系统调用/页错误处理；真实 OS 还要处理嵌套中断、信号、审计、SMP 同步等。 |
| 系统调用 ABI 与分发：`a0` 编号、`a1~a5` 参数、`a0` 返回值、`syscalls[]` 表、非法编号 `-E_INVAL` | 系统调用接口/用户内核边界 | 原理：系统调用是用户程序请求内核服务的唯一合法入口，需要约定参数传递、返回值和错误码。实验用寄存器传参 + 固定调用号表，省略了参数深拷贝、信号中断、`ERESTART` 等真实内核细节。 |
| PCB 与进程状态机：`proc_struct`、`UNINIT/RUNNABLE/SLEEPING/ZOMBIE`、`proc_list`/hash、`parent/cptr/yptr/optr` | 进程管理与进程控制块 | 原理：PCB 记录进程身份、状态、资源和切换上下文。实验的 PCB 只保留教学必需字段（无 fd、信号、凭据、优先级、cgroup），状态机也只有四个状态；真实 `task_struct` 复杂得多。 |
| 地址空间管理：`mm_struct`、vma、页目录、`satp`、PTE 权限 | 虚拟内存管理 | 原理：每个进程有独立虚拟地址空间，页表完成 VA→PA 映射与权限检查。实验实现 Sv39 三级页表与 vma 区间管理，但没有按需分页、swap、文件映射（仅 COW 触及缺页）；真实 OS 还有 page cache、反向映射、页回收、NUMA 等。 |
| 进程生命周期：`do_fork → copy_mm → dup_mmap → copy_range`、`do_execve/load_icode`、`do_wait`、`do_exit` | 进程创建、程序装载、父进程回收 | 原理：fork 复制地址空间，exec 替换映像，exit 僵尸化，wait 回收。实验的 exec 失败直接 `do_exit`（Linux 会保留旧映像并返回错误），wait 只支持“指定子进程/任意子进程”，没有信号和作业控制。 |
| 调度与抢占：时钟中断、`need_resched`、`schedule`、`proc_run`、`switch_to` | CPU 调度与上下文切换 | 原理：时钟中断驱动抢占，调度器选下一个进程并切换上下文。实验是简单的时间片轮转（按 `proc_list` 环形扫描）；真实 OS 有 CFS/实时调度、优先级、多核负载均衡等。 |
| 临界区与引用计数：`local_intr_save/restore`、`mm_lock`、`mm_count`、`page ref` | 并发控制与资源生命周期 | 原理：共享结构需要互斥，引用计数决定共享对象何时释放。实验在单核上用关中断和睡眠锁，真实 OS 需要原子指令、自旋锁、RCU、内存屏障和 SMP TLB shootdown。 |
| COW：`PTE_COW`、`do_pgfault`、`ref > 1` 复制、`ref == 1` 快路径 | 写时复制与按需分页 | 原理：fork 后父子共享只读页，写入触发缺页再复制，减少 fork 开销。实验只对可写页打 COW，没有 swap/文件页；真实 OS 还要处理 page cache、huge page 以及 Dirty COW 类安全问题。 |

总体差异：本实验是“教学裁剪版”，保留了机制主干（特权级、页表、PCB、生命周期、COW），去掉了性能、安全、持久化和多核复杂度。先理解这条主干，再对照真实内核（Linux）就能把 `task_struct`、`mm_struct`、`vm_area_struct`、`do_fork` 等概念一一映射回去。

#### 2. OS 原理中重要但本实验未覆盖的知识点

1. **文件系统与持久化**：VFS、inode/目录、页缓存回写、日志与崩溃一致性。
2. **设备驱动与 I/O 子系统**：中断驱动 I/O、DMA、块层调度、字符设备。
3. **进程间通信与信号**：管道、共享内存、消息队列、`signal` 与信号处理。
4. **多线程与多核**：SMP、原子操作、自旋锁、内存屏障、RCU、TLB shootdown。
5. **高级内存管理**：按需分页、swap 换页、`mmap` 文件映射、页回收、反向映射、NUMA、大页。
6. **高级调度与实时性**：CFS、优先级/实时调度、多核负载均衡。
7. **安全与隔离**：权限模型、capabilities、ASLR、seccomp、侧信道。
8. **虚拟化/容器、电源管理、热插拔**等系统级功能。

### AI 协作开发的经验

1. **提示词要写“工程约束”，而不是泛泛描述功能。** 本实验使用 `[RELY]/[GUARANTEE]/[SPECIFICATION]` 结构，把字段名（`proc->pgdir`、`lsatp`、`tval`）、失败路径、临界区、返回值约定都写死，显著减少了 AI 套用经典 x86 ucore 命名（`cr3`、`lcr3`、`badvaddr`）或忽略工程差异的问题。
2. **先让 AI 读工程，再让它写代码。** 同一份“创建进程”逻辑在不同 lab 底本里的字段、接口和陷阱不同，模型记忆容易过时；要求“以仓库真实代码为准、先引用再实现”比直接给功能描述可靠得多。
3. **用可观察结果闭环，而不是相信“看起来对”。** 每个模块都先定义验收标准（`[Test ...] PASS`、`forktest`、`exit pass.`、`make grade`、`cowtest pass.`），AI 改完必须编译、跑 qemu/grade、看串口日志。我们实际通过实测才发现 `grade.sh` 的 CRLF 在 WSL 下无法执行、GCC16 会把 `divzero` 优化掉等环境问题，从而学会区分“代码 bug”和“环境差异”。
4. **失败路径和并发细节必须人工重点审查。** AI 很容易写出“成功路径正确、失败路径漏回收”的代码：`do_fork` 的逆序回滚、`dup_mmap` 失败后由 `copy_mm` 统一清理、`copy_range` 中 `page_insert` 失败要 `free_page`、`do_kill`/`do_exit` 的临界区范围，都是提示词里显式约束并经人工复核后才稳定下来。
5. **小步迭代并保留“问题—策略—结果”记录。** 每个模块按“写提示词 → 生成 → 测试 → 修提示词 → 再生成”的循环推进，并把迭代过程写进报告；这些记录反过来成为下一轮的上下文，减少重复踩坑，也方便答辩时解释为什么这样设计。
6. **多工具/多模型交叉验证。** 用 Claude Code 做整体实现和代码审查、Codex 做局部修改与报告整理，不同模型对同一段代码的质疑能暴露单模型盲区；最终以编译和测试结果为准，而不是以模型的“自信程度”为准。
7. **人的职责是架构、约束和验收。** AI 擅长样板代码、查符号、补注释、整理文档；但状态机设计、临界区范围、失败路径、安全边界和测试标准必须由人把关。比如“exec 失败为什么必须 `do_exit` 而不是返回错误”“为什么先切内核页表再释放用户页表”，都需要人给出明确约束，AI 才不会写出想当然的实现。
8. **认识到 AI 的局限。** AI 可能“自信地”给出看似合理但不满足工程约定的代码（例如删掉未使用的 `share` 参数、把 `exec` 失败当普通错误返回、忘记 `sscratch` 切换），因此提示词约束、代码审查和自动化测试三者缺一不可。

---

