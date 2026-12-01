# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab X: [实验名称] |
| **小组成员** | 学号1-姓名1、学号2-姓名2、学号3-姓名3 |
| **完成日期** | YYYY-MM-DD |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 学号1-姓名1 | [练习或模块名称] |
| 学号2-姓名2 | [练习或模块名称] |
| 学号3-姓名3 | [练习或模块名称] |

实验报告如何分工？

---

## 一、实验目的

<!-- 说明本次实验的主要目标和预期成果 -->

本实验的主要目的是：

1. [目的1：例如，理解用户态进程如何通过系统调用进入内核]
2. [目的2：例如，掌握进程创建、执行、退出的完整生命周期]
3. [目的3：例如，学习使用 AI 辅助开发操作系统核心功能]

---

## 二、实验环境

你们使用的 AI 工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 学号1-姓名1 | [例如：Cline（VS Code插件） / Claude Code（终端 Agent） / DeepSeek Harness等] | [例如：Claude Sonnet 4.5 / GPT-5.5 / DeepSeek-V4-Flash等] | [可选：特殊配置等] |
| 学号2-姓名2 | | | |
| 学号3-姓名3 | | | |

**说明：**
- **AI 编程工具**：指具体使用的终端工具、编辑器插件、桌面应用或浏览器界面
- **底层模型**：指该工具使用的大语言模型及版本

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

[请用自己的话描述本章实验的核心主线，例如：
- 本章围绕哪个核心主题展开？（例如：用户进程管理、虚拟内存、文件系统等）
- 整个实验解决什么问题？（例如：如何让用户程序运行在操作系统之上）]

### 2.2 功能的逐步实现

[说明本章实验是按照什么顺序逐步实现各个功能的，以及为什么要按这个顺序，例如：

1. 首先实现**功能A** → 为什么首先实现这个？（例如：建立系统调用接口是后续所有用户态功能的基础）
2. 接着再完善**功能B** → 为什么接着实现这个？（例如：有了系统调用后，需要能够加载和启动第一个用户进程）
3. 然后完成**功能C** → 为什么然后实现这个？（例如：有了第一个进程后，需要实现进程复制功能）
4. 最后补充了**功能D** → 为什么最后实现这个？（例如：最后完善进程退出和清理机制，形成完整闭环）]

---

## 四、实验内容与实现

<!-- 
说明：本部分按照 exercises 文档中的练习顺序组织
每个功能模块或者练习中可能包含多项任务，请根据实际情况调整
-->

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
- `make grade` 总分 123/130（除本机 GCC16 优化导致 `divzero` 未真正除零外，其余用户程序检查通过）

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
- `make grade` **123/130**（仅本机 GCC16 导致 `divzero` 未真正除零）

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
- `make grade` **123/130**（仅本机 GCC16 导致 `divzero` 未真正除零）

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
- `make grade` **123/130**（仅本机 GCC16 导致 `divzero` 未真正除零）

**关键改进点总结：**
1. `do_exit` 严格遵守「先切内核页表、再释放用户页表」「先处理 mm、再僵尸化、再唤醒父进程/过继子进程」的顺序。
2. 僵尸进程的摘链与资源回收统一交给父进程 `do_wait`，`do_exit` 不提前摘链、不释放 kstack/PCB。
3. `do_yield` 只置 `need_resched`、`do_kill` 只置 `PF_EXITING`，与调度点和 trap 返回路径的既有状态机保持一致。

---

### 练习：[练习标题]

**负责人：** [学号-姓名]

[按照练习的具体要求进行解答]

---

### Challenge：[Challenge标题]

**负责人：** [学号-姓名]

[按照Challenge的具体要求进行解答]

---

## 五、测试与验证

<!-- 根据该实验的具体情况，提供完整的测试运行截图，应包含：
- 编译及运行成功的输出（make qemu），可能有多个
- 测试通过的结果（make grade），只有一个
-->

本阶段覆盖功能模块一、功能模块二、功能模块三、功能模块四的编译、运行与评分验证。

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
- `divzero` 在本机 GCC 16 下被优化为常量比较，未真正执行除零指令，故缺少 `value is -1.`（课程旧版工具链预期可通过）
- **Total Score: 123/130**

**测试截图：**

![测试结果截图](./images/test_result.png)

---

## 六、实验总结与收获

### 对操作系统的理解

1. 列出你们认为本实验中重要的知识点，以及与对应的 OS 原理中的知识点，并简要说明二者的含义、关系和差异
2. 列出你们认为 OS 原理中很重要、但在本实验中没有对应上的知识点

### AI 协作开发的经验

[写出你们在与 AI 协作过程中实际收获的经验或者感悟]

---

