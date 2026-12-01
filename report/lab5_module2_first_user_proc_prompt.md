# Lab5 功能模块二提示词：创建加载第一个用户进程功能

依据实验指导书：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块二](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_2_1_exercises.html)
- [用户进程](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_3_2_create_user_process.html)
- [第一次进入用户态](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_3_4_first_user.html)

````markdown
[PROMPT]
**任务**：修改 `kern/process/proc.c`（如声明需同步则同时修改 `kern/process/proc.h`），完成「创建加载第一个用户进程」功能模块。

本模块负责把系统从「只有内核线程在运行」推进到「第一个用户程序真正开始执行」，形成完整启动链：
`proc_init` 建立 idleproc 并创建 `init_main` → `init_main` 创建 `user_main` 并用 `do_wait` 等待用户进程收束 → `user_main` 通过镜像内嵌二进制调用 `kernel_execve` → `kernel_execve` 搭出可走 trap 返回路径的执行上下文 → `do_execve` 回收旧地址空间并触发装载 → `load_icode` 解析 ELF、建立用户地址空间与用户栈、设置 trapframe，使 CPU 能从用户入口经 `sret` 进入 U 态执行。

- `alloc_proc` / `kernel_thread`：在 lab4 基础上更新，使 PCB 与内核线程创建路径兼容用户进程所需的新字段与父子关系。
- `init_main`：启动过渡控制点；创建 `user_main`，并在后续正确等待/回收用户进程。
- `user_main`：选择镜像中的目标用户二进制并调用 `kernel_execve`，自身不是长期业务线程。
- `kernel_execve`：不能只调用 `do_execve`；必须让执行流真正进入 trap 返回路径，从而 `sret` 到用户态。
- `do_execve`：替换当前进程映像前先回收旧 `mm`，再装载新程序并更新进程名等上下文。
- `load_icode`：建立新 mm/页表、装入 ELF LOAD 段、创建用户栈，并把 trapframe 配成可从用户入口执行的状态（入口地址、用户栈顶、`sstatus` 特权级位）。
- `do_wait`：保证父子关系、僵尸回收与睡眠唤醒一致，使 `init_main` 能正确等到用户进程退出。

本模块不负责：系统调用分发层（`exception_handler`/`syscall`/`sys_*`）、页复制 `copy_range`/`dup_mmap`（进程复制模块）、以及 `do_exit`/`do_yield`/`do_kill` 本体（其余系统调用模块）。可调用这些已有接口，但不得在本任务中改写其约定。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在标记为「lab5」/「YOUR CODE」（及本模块相关的 lab4 更新点）的占位位置补全。
- 不得改动 `struct trapframe`、`struct pushregs`、`struct mm_struct`、`struct vma_struct` 的字段布局定义。
- `struct proc_struct` 已包含 `exit_code`/`wait_state`/`cptr`/`yptr`/`optr`/`pgdir` 等字段，应按工程真实定义使用，不得擅自增删字段。
- 不得引入与本模块无关的功能。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准；宏名、字段名、函数签名必须与工程一致（本工程页表基址字段为 `pgdir`，加载页表用 `lsatp`，boot 页表为 `boot_pgdir_va`/`boot_pgdir_pa`），不得凭记忆写成其他命名。

[RELY]
// 进程/等待相关
enum proc_state { PROC_UNINIT, PROC_SLEEPING, PROC_RUNNABLE, PROC_ZOMBIE };
#define PROC_NAME_LEN 15
#define MAX_PROCESS 4096
#define MAX_PID (MAX_PROCESS * 2)
#define PF_EXITING 0x00000001
#define WT_INTERRUPTED 0x80000000
#define WT_CHILD (0x00000001 | WT_INTERRUPTED)
#define CLONE_VM 0x00000100
#define KSTACKSIZE (KSTACKPAGE * PGSIZE)

struct proc_struct {
    state, pid, runs, kstack, need_resched, parent, mm, context, tf,
    pgdir,          // 页目录物理地址（本工程不用 cr3 字段名）
    flags, name, list_link, hash_link,
    exit_code, wait_state, cptr, yptr, optr
};
extern struct proc_struct *idleproc, *initproc, *current;

// 虚拟内存 / 用户布局
#define USTACKTOP USERTOP
#define USTACKSIZE (USTACKPAGE * PGSIZE)
#define VM_READ 0x1
#define VM_WRITE 0x2
#define VM_EXEC 0x4
#define VM_STACK 0x8
#define PTE_USER (PTE_R | PTE_W | PTE_X | PTE_U | PTE_V)
struct mm_struct { ...; pde_t *pgdir; int mm_count; ... };
struct vma_struct { vm_start, vm_end, vm_flags, ... };

// ELF
#define ELF_MAGIC 0x464C457FU
#define ELF_PT_LOAD 1
#define ELF_PF_X 1
#define ELF_PF_W 2
#define ELF_PF_R 4
struct elfhdr { e_magic, e_entry, e_phoff, e_phnum, ... };
struct proghdr { p_type, p_flags, p_offset, p_va, p_filesz, p_memsz, ... };

// trap / 特权级
struct trapframe { gpr(sp,a0..), status, epc, tval, cause; };
SSTATUS_SPP / SSTATUS_SPIE / SSTATUS_SIE
// sret 时：SPP=0 回到 U 态；SPIE 影响返回后中断使能恢复

// 已有可调用接口（本模块只组合，不重写其语义）
mm_create / mm_destroy / mm_map / exit_mmap / mm_count_inc / mm_count_dec / user_mem_check
setup_pgdir / put_pgdir / pgdir_alloc_page / page_insert / alloc_page / free_page
PADDR / page2kva / kva2page / lsatp / boot_pgdir_va / boot_pgdir_pa
do_fork / wakeup_proc / schedule / set_proc_name / find_proc / kernel_thread_entry
KERNEL_EXECVE / KERNEL_EXECVE2 宏（把用户程序名映射到镜像内嵌二进制符号）
kernel_execve_ret / __trapret（trap 返回路径相关，若工程已提供则直接依赖）
E_NO_MEM / E_INVAL / E_INVAL_ELF / E_BAD_PROC / E_NO_FREE_PROC

[GUARANTEE]
必须实现或完善的主要接口：
```c
static struct proc_struct *alloc_proc(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

你可以根据需要添加：
- static 辅助函数（仅本模块内部使用）
- 模块内部宏定义 / 静态变量

不得新增改变公开 ABI 的接口；不得修改用户态库与系统调用编号约定。

[SPECIFICATION]
## alloc_proc
**Pre-Condition**:
- 内核堆分配器可用。

**Post-Condition**:
- 成功时返回一块字段已初始化到安全默认值的 PCB：`state=PROC_UNINIT`、`pid=-1`、`runs=0`、`kstack=0`、`need_resched=0`、`parent=NULL`、`mm=NULL`、`context` 清零、`tf=NULL`、`pgdir=boot_pgdir_pa`、`flags=0`、`name` 清零，并且用户进程相关字段 `exit_code=0`、`wait_state=0`、`cptr=yptr=optr=NULL`。
- 内存不足时返回 NULL，不留下半初始化对象。

**Requirements**:
- 必须显式清零 `context` 与进程关系指针；残留垃圾值会导致后续调度/等待断言失败。

## kernel_thread
**Pre-Condition**:
- `fn`/`arg` 合法；进程系统已可创建新线程。

**Post-Condition**:
- 构造内核线程首次运行所需的临时 trapframe：函数入口与参数放入约定寄存器，`epc` 指向 `kernel_thread_entry`，`status` 保持 S 态返回语义（置 SPP/SPIE、清 SIE）。
- 通过 `do_fork`（可带 `CLONE_VM`）创建新内核线程，返回子线程 pid 或负错误码。

## init_main
**Pre-Condition**:
- 当前进程为 initproc；调度与进程创建接口可用。

**Post-Condition**:
- 已创建以 `user_main` 为入口的内核线程，并进入等待用户进程退出的收束逻辑。
- 用户进程全部退出后，`init_main` 作为启动收尾控制点保持内核状态可观察、可收束（不应因等待逻辑错误而永久睡眠或漏回收）。

  **Case 1（正常启动）**:
  - 成功创建 `user_main` 对应线程后，通过 `do_wait` 等待子进程（用户进程）结束；等待语义与僵尸回收一致。

  **Case 2（创建失败）**:
  - 无法创建 `user_main` 时必须明确失败（如 panic/返回错误），不得假装启动成功。

**Requirements**:
- `init_main` 不是业务线程；它的职责是拉起第一个用户程序并负责收尾等待。

## user_main
**Pre-Condition**:
- 作为内核线程被调度运行；镜像中已嵌入目标用户程序二进制符号。

**Post-Condition**:
- 通过 `KERNEL_EXECVE`/`KERNEL_EXECVE2`（或等价方式）选中目标用户二进制并调用 `kernel_execve`。
- 成功路径下，本线程上下文被转换为用户进程执行流，不再以普通内核线程业务逻辑继续运行。

**Requirements**:
- 只负责“选中并启动”，不在此实现 ELF 解析与页表装载细节。

## kernel_execve
**Pre-Condition**:
- `name`/`binary`/`size` 描述一个待执行的用户程序映像；当前进程可被替换为用户进程。

**Post-Condition**:
- 已完成“装载准备 + 真正切入 trap 返回路径”两件事：新程序映像与 trapframe 就绪后，CPU 能经通用异常返回路径执行 `sret` 进入 U 态。
- 不能只调用 `do_execve` 后在 S 态普通返回；那样只完成准备，不会自动开始跑用户程序。

  **Case 1（装载与切换成功）**:
  - 用户程序从入口开始执行；本函数在成功切换路径上不再按普通内核函数语义返回到调用点继续“内核业务”。

  **Case 2（装载失败）**:
  - 返回负错误码；不进入用户态，不破坏内核可继续运行的基本状态。

**Requirements**:
- 关键可验证点是：返回用户态依赖 trapframe 中的入口地址、用户栈指针、以及 `sstatus` 特权级位；三者必须与 U 态执行语义一致。
- 实现可借助工程已有的 trap 返回设施（例如构造可恢复的 trapframe 并进入 `__trapret`/`kernel_execve_ret`，或等价地走异常返回路径）；规格约束的是“必须进入返回路径”，不规定唯一写法。

## do_execve
**Pre-Condition**:
- `name` 指向长度合法的程序名；`binary`/`size` 指向待装载映像。
- 若参数来自用户地址空间，必须先通过 `user_mem_check`（或等价检查）确认可读；非法则返回错误且不替换映像。

**Post-Condition**:
- 成功时：旧 `mm`（若存在）已被正确回收或解除引用，新程序已由 `load_icode` 装入，进程名等上下文已更新，当前进程表现为执行新映像。
- 失败时：不留下“旧 mm 已释放但新映像未建立”的半切换状态；返回负错误码。

  **Case 1（当前无用户 mm）**:
  - 直接进入新程序装载。

  **Case 2（当前已有用户 mm）**:
  - 先切换到内核页表并处理旧 mm 引用计数；计数降到 0 时释放映射/页目录/mm，再装载新程序。

  **Case 3（参数非法或装载失败）**:
  - 返回错误；进程仍停留在可定义的一致状态。

**Requirements**:
- “先回收旧地址空间，再装载新程序”的顺序是正确性约束，可用退出后内存/页表状态观察。

## load_icode
**Pre-Condition**:
- `current->mm == NULL`（调用方已处理旧地址空间）；`binary` 指向 ELF 映像。

**Post-Condition**:
- 成功时：
  - 新建 `mm` 与页目录（内核映射部分与 boot 页表一致）；
  - 为每个 `ELF_PT_LOAD` 段建立 VMA 与页映射，装入文件内容并为 BSS 清零；
  - 建立用户栈区（`USTACKTOP-USTACKSIZE` ~ `USTACKTOP`）并分配必要栈页；
  - `current->mm`/`current->pgdir` 指向新地址空间，并通过 `lsatp` 加载新页表；
  - `current->tf` 被设置为：`epc=elf->e_entry`，`gpr.sp=USTACKTOP`，`status` 清 `SSTATUS_SPP`（使 `sret` 回 U 态）并保持可恢复的中断使能语义。
- ELF 非法或内存不足时返回负错误码，并回滚已分配的 mm/页目录/映射，避免泄漏。

  **Case 1（合法 ELF）**:
  - 完成上述装载与 trapframe 配置，返回 0。

  **Case 2（`e_magic` 非法或段参数不合法，如 `p_filesz > p_memsz`）**:
  - 返回 `-E_INVAL_ELF`（或工程约定的等价错误），不进入用户态。

  **Case 3（页面/ VMA 分配失败）**:
  - 返回 `-E_NO_MEM`，清理已创建资源。

**Requirements**:
- 权限位必须由段标志推导到页表权限（读/写/执行/用户），用户页需带用户可访问语义。
- trapframe 三项（入口、用户栈顶、SPP=0）是“第一次进入用户态”的可验证硬约束。

## do_wait
**Pre-Condition**:
- `pid` 为等待目标：`0` 表示等待任意子进程，正值表示指定子进程；`code_store` 可为 NULL 或指向可写用户内存。

**Post-Condition**:
- 成功回收一个处于 `PROC_ZOMBIE` 的目标子进程：可选地把退出码写回 `code_store`，释放其内核栈与 PCB，维护进程树/哈希关系，返回被回收进程的 pid。
- 若存在符合条件的子进程但尚未退出：当前进程进入可被唤醒的等待状态（与 `WT_CHILD` 语义一致），调度出去；被唤醒后继续查找。
- 若根本没有符合条件的子进程：返回 `-E_BAD_PROC`。
- 若 `code_store` 非空但用户内存不可写：返回错误，且不破坏内核状态。

  **Case 1（找到僵尸子进程）**:
  - 完成回收并返回其 pid。

  **Case 2（有子进程但都未退出）**:
  - 睡眠等待，唤醒后重试。

  **Case 3（无匹配子进程）**:
  - 返回 `-E_BAD_PROC`。

**Requirements**:
- 等待/唤醒/僵尸回收必须与 `do_exit` 设置的状态机一致，保证 `init_main` 不会漏回收或永久阻塞。
- 用户指针不可直接信任。

**Requirements（模块级）**:
- 整条链路的对外可观察结果：第一个用户程序能被装入、能切换到用户态执行，退出后能被父进程（`init_main` 路径）正确等待回收。
- `kernel_execve` 与 `load_icode` 的分工必须清晰：前者保证“切过去”，后者保证“准备好可切的用户上下文”。
- 每一条关键需求都应能对应到 `make qemu` 启动用户程序、`test_lab5_process_create`、以及 exit/wait 相关用户测试的观察点。
````
