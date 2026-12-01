# Lab5 功能模块三提示词：复制用户进程功能

依据实验指导书：
- [提示词工程：写给AI的需求规格](http://oslab.mobisys.top/lab2026/_book/lab0.5/2_prompt_engineering.html)
- [本实验的标准提示词结构](http://oslab.mobisys.top/lab2026/_book/lab0.5/3_prompt_structure.html)
- [练习 · 功能模块](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_2_1_exercises.html)
- [系统调用实现](http://oslab.mobisys.top/lab2026/_book/lab5/lab5_3_3_syscall.html)

````markdown
[PROMPT]
**任务**：修改 `kern/process/proc.c`、`kern/mm/vmm.c` 与 `kern/mm/pmm.c`（如声明需同步则同时修改对应头文件），完成「复制用户进程」功能模块。

本模块负责把父进程的执行环境完整复制为一个新的子进程，使子进程拥有自己的进程控制块、内核栈、trapframe 和用户地址空间映像，形成
`do_fork → copy_mm → dup_mmap → copy_range` 的复制链，并把子进程接入进程树，让调度器立即可见。

- `do_fork`：整条链路的总入口。分配 PCB 与内核栈、建立父子关系、按标志共享或复制地址空间、布置 trapframe 与首次调度上下文，在临界区内分配 pid 并把子进程挂入 `proc_list` 与 hash 表，最后置为就绪并返回子进程 pid。
- `copy_mm`：在 lab4 已有实现基础上的更新点。按 `clone_flags` 决定新进程是共享还是复制地址空间；普通 fork 走复制路径，内核线程（`current->mm == NULL`）不建立用户地址空间。
- `dup_mmap`：按 vma 粒度复制父进程的全部合法虚拟内存区域，保持区间顺序与权限一致。
- `copy_range`：按页粒度复制页面内容，并在子进程页表中建立与新物理页的映射。

本模块不负责：`alloc_proc`/`setup_kstack`/`put_kstack`/`copy_thread`/`get_pid`/`set_links`/`hash_proc`/`wakeup_proc` 等基础接口的本体（模块二已实现，本模块只调用）；`do_exit`/`do_yield`/`do_kill`（模块四）；系统调用分发层（模块一）；`load_icode`/`do_execve`/`do_wait`（模块二）。可调用这些已有接口，但不得在本任务中改写其约定。

**操作要求**：
- 必须在项目中修改实际文件，而不是仅展示代码片段。
- 保留文件中现有代码；只在标记为「lab5」/「YOUR CODE」（及本模块相关的 lab4 更新点）的占位位置补全。
- 只修改上述四个函数及必要的 static 辅助函数；不得改动 `struct proc_struct`、`struct mm_struct`、`struct vma_struct`、`struct trapframe` 的字段布局定义。
- 凡是涉及进程树、hash 表、状态位、页表、vma 链表的修改，都必须在合适的临界区内完成（`local_intr_save/local_intr_restore`、`lock_mm/unlock_mm`）。
- 不得引入与本模块无关的功能，不得用「先返回 0 假装成功」的方式绕过复制。

**输出要求**：
- 直接进行文件操作。
- 以工程真实代码及下列 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 为准；宏名、字段名、函数签名必须与工程一致。本工程页目录字段为 `proc->pgdir`（物理地址）与 `mm->pgdir`（虚拟地址），加载页表用 `lsatp`，boot 页表为 `boot_pgdir_va`/`boot_pgdir_pa`，不得凭记忆写成 `cr3` 或其他命名。

[RELY]
```c
// 进程状态 / 标志 / 常量
enum proc_state { PROC_UNINIT, PROC_SLEEPING, PROC_RUNNABLE, PROC_ZOMBIE };
#define MAX_PROCESS     4096
#define MAX_PID         (MAX_PROCESS * 2)
#define PF_EXITING      0x00000001
#define WT_INTERRUPTED  0x80000000
#define WT_CHILD        (0x00000001 | WT_INTERRUPTED)
#define CLONE_VM        0x00000100
#define KSTACKPAGE      2
#define KSTACKSIZE      (KSTACKPAGE * PGSIZE)
#define E_NO_MEM        4   // 内存不足
#define E_NO_FREE_PROC  5   // 进程数超限

struct proc_struct {
    enum proc_state state;
    int pid;
    uintptr_t kstack;
    volatile bool need_resched;
    struct proc_struct *parent;
    struct mm_struct *mm;
    struct context context;
    struct trapframe *tf;
    uintptr_t pgdir;        // 页目录物理地址，供 proc_run 的 lsatp 使用
    uint32_t flags;
    char name[PROC_NAME_LEN + 1];
    list_entry_t list_link;
    list_entry_t hash_link;
    int exit_code;
    uint32_t wait_state;
    struct proc_struct *cptr, *yptr, *optr;
};
extern struct proc_struct *idleproc, *initproc, *current;
extern list_entry_t proc_list;      // 所有进程的链表
// hash_list[pid_hashfn(pid)] 为 pid 哈希桶；hash_proc/unhash_proc/find_proc 维护
static list_entry_t hash_list[HASH_LIST_SIZE];
static int nr_process;

// mm / vma
struct mm_struct {
    list_entry_t mmap_list;         // 按 vm_start 有序的 vma 链表
    struct vma_struct *mmap_cache;
    pde_t *pgdir;                   // 页目录虚拟地址
    int map_count;
    int mm_count;                   // 共享该 mm 的进程数
    lock_t mm_lock;
};
struct vma_struct {
    struct mm_struct *vm_mm;
    uintptr_t vm_start, vm_end;
    uint32_t vm_flags;
    list_entry_t list_link;
};
#define VM_READ   0x1
#define VM_WRITE  0x2
#define VM_EXEC   0x4
#define VM_STACK  0x8
#define le2vma(le, member)  to_struct((le), struct vma_struct, member)
#define le2proc(le, member) to_struct((le), struct proc_struct, member)

// 页表 / 物理页
#define PGSIZE      4096
#define NPTEENTRY   512
#define PTSIZE      (PGSIZE * NPTEENTRY)
#define USERTOP     0x80000000
#define USERBASE    0x00200000
#define USER_ACCESS(start, end) (USERBASE <= (start) && (start) < (end) && (end) <= USERTOP)
#define PTE_V       0x001
#define PTE_USER    (PTE_R | PTE_W | PTE_X | PTE_U | PTE_V)
pte_t *get_pte(pde_t *pgdir, uintptr_t la, bool create);
int page_insert(pde_t *pgdir, struct Page *page, uintptr_t la, uint32_t perm);
struct Page *pte2page(pte_t pte);
void *page2kva(struct Page *page);
struct Page *alloc_page(void);
void free_page(struct Page *page);
uintptr_t PADDR(void *kva);

// 已有可调用接口（本模块只组合，不重写其语义）
struct proc_struct *alloc_proc(void);
int setup_kstack(struct proc_struct *proc);
void put_kstack(struct proc_struct *proc);
void copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf);
int get_pid(void);
void set_links(struct proc_struct *proc);     // 加入 proc_list、建立 cptr/yptr/optr，并 nr_process++
void hash_proc(struct proc_struct *proc);
void wakeup_proc(struct proc_struct *proc);   // 置 PROC_RUNNABLE 并清 wait_state（内部自带临界区）
struct mm_struct *mm_create(void);
void mm_destroy(struct mm_struct *mm);
int setup_pgdir(struct mm_struct *mm);
void put_pgdir(struct mm_struct *mm);
void exit_mmap(struct mm_struct *mm);
int mm_count_inc(struct mm_struct *mm);
int mm_count_dec(struct mm_struct *mm);
struct vma_struct *vma_create(uintptr_t vm_start, uintptr_t vm_end, uint32_t vm_flags);
void insert_vma_struct(struct mm_struct *mm, struct vma_struct *vma);
void lock_mm(struct mm_struct *mm);
void unlock_mm(struct mm_struct *mm);
#define local_intr_save(x)    do { x = __intr_save(); } while (0)
#define local_intr_restore(x) __intr_restore(x);
```

[GUARANTEE]
```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);            // kern/process/proc.c
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);                  // kern/process/proc.c
int dup_mmap(struct mm_struct *to, struct mm_struct *from);                          // kern/mm/vmm.c
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);  // kern/mm/pmm.c
```

不得新增改变公开 ABI 的接口；可以添加仅本模块内部使用的 static 辅助函数。

[SPECIFICATION]
## do_fork
**Pre-Condition**:
- 当前进程为 `current`，进程数未达上限；`clone_flags` 取值合法；`stack` 可为 0（创建内核线程）；`tf` 非空。
- `current->wait_state == 0`（父进程当前不在等待中，否则断言失败）。

**Post-Condition**:
- 成功时返回新子进程的 pid，且子进程满足：
  - `parent = current`，`pid` 唯一，`kstack` 已分配；
  - 已按 `clone_flags` 完成地址空间共享或复制；
  - `tf`/`context` 已由 `copy_thread` 布置为「首次被调度即可运行」；
  - 已加入 hash 表与 `proc_list`，父子/兄弟关系（`cptr/yptr/optr`）正确，`nr_process` 已相应增加；
  - `state = PROC_RUNNABLE`，调度器可立即看到并调度它。
- 失败时返回负错误码，并回滚已分配资源，不留下半初始化进程或已挂入链表的对象。

  **Case 1（普通用户进程 fork）**:
  - `copy_mm` 创建独立的 mm 与页目录，复制父进程全部 vma 与页内容；子进程与父进程的地址空间自此互不影响。

  **Case 2（内核线程，`current->mm == NULL`）**:
  - `copy_mm` 直接成功返回，不为子进程创建用户地址空间；子进程的 `pgdir` 保持指向内核页表（`boot_pgdir_pa`）。

  **Case 3（`CLONE_VM`，共享地址空间）**:
  - 子进程共享父进程的 mm，引用计数增加；不复制页。

  **Case 4（进程数达到 `MAX_PROCESS`）**:
  - 返回 `-E_NO_FREE_PROC`，不分配任何资源。

  **Case 5（PCB / 内核栈 / mm / 页目录 / 页复制任一步失败）**:
  - 返回相应负错误码，并按「页映射 → 页目录 → mm → 内核栈 → PCB」的逆序回收已分配资源。

**Requirements**:
- 分配 pid、加入 hash 表、建立进程树关系三者必须放在同一关中断临界区内，对外表现为原子完成。
- 不得重复实现 `copy_thread` 的语义；子进程「fork 返回 0」由 `copy_thread` 设置 `gpr.a0 = 0` 保证。
- 失败路径的清理顺序必须与已分配资源严格对应，避免重复释放或内存泄漏。
- 子进程只有经过 `wakeup_proc` 变为 `PROC_RUNNABLE` 后才算「可被调度器立即看到」。

## copy_mm
**Pre-Condition**:
- `current` 是父进程/父线程；`proc` 是刚分配好 PCB、尚未接入进程树的新进程。
- `proc->mm` 与 `proc->pgdir` 尚未设置。

**Post-Condition**:
- 成功返回 0，且 `proc->mm` 与 `proc->pgdir` 被正确设置：
  - 共享路径：`proc->mm = oldmm`，`mm_count` 增加；
  - 复制路径：新的 `mm` 与新的页目录，vma 与页内容均为独立副本，`mm_count` 相应增加；
  - `proc->pgdir = PADDR(mm->pgdir)`（页目录物理地址，供 `proc_run` 的 `lsatp` 使用）。
- 失败返回负错误码，`proc->mm`/`proc->pgdir` 保持未设置，且不遗留新分配的资源。

  **Case 1（`oldmm == NULL`，内核线程）**:
  - 直接返回 0，不创建用户地址空间。

  **Case 2（`CLONE_VM`）**:
  - 共享 `oldmm`，只增加引用计数，不复制页。

  **Case 3（普通复制）**:
  - 顺序为 `mm_create` → `setup_pgdir` → `lock_mm(oldmm)` → `dup_mmap(mm, oldmm)` → `unlock_mm(oldmm)`；
  - 成功后引用计数加一。

  **Case 4（复制失败）**:
  - 对已复制部分依次 `exit_mmap` → `put_pgdir` → `mm_destroy`；返回 `-E_NO_MEM`。

**Requirements**:
- 共享与复制语义必须严格区分，普通 fork 不得退化成共享。
- `dup_mmap` 必须在持有 `oldmm` 的 `mm_lock` 时调用，避免父进程地址空间在复制期间被并发修改。
- `mm_count` 的增减必须与 mm 的生命周期匹配；失败路径不得使引用计数失衡。
- `setup_pgdir` 新建的页目录只复制内核映射（来自 `boot_pgdir_va`），用户映射由 `dup_mmap` 建立。

## dup_mmap
**Pre-Condition**:
- `to`/`from` 非空；`to` 是子进程的新 mm，`from` 是父进程 mm（调用时已加锁）。

**Post-Condition**:
- 子进程 `to` 获得与父进程一一对应的 vma 集合：区间 `[vm_start, vm_end)` 与 `vm_flags` 完全一致，且在 `to->mmap_list` 中保持按地址有序、互不重叠。
- 每个 vma 区间内，父进程已映射的有效页都被 `copy_range` 复制到子进程页表的同一虚拟地址。
- 成功返回 0；任一 vma 创建或页复制失败返回 `-E_NO_MEM`，由调用者统一回收。

**Requirements**:
- 必须使用 `vma_create` + `insert_vma_struct` 建立新 vma，不得直接复制链表节点或共享同一个 `vma_struct`。
- 普通 fork 路径下 `share` 应为 `false`（本实验不做写时复制）。
- 遍历方向必须与 `insert_vma_struct` 的有序插入兼容，最终子进程 vma 链表的顺序与区间正确。

## copy_range
**Pre-Condition**:
- `[start, end)` 已按页对齐且位于用户可访问范围（`USER_ACCESS(start, end)`）；`to`/`from` 为两个进程的页目录。

**Post-Condition**:
- 对父进程 `from` 中每个有效 PTE（`PTE_V`）：
  - 在子进程 `to` 的相同虚拟地址分配新的物理页；
  - 新页内容与源页逐字节一致；
  - 新页以与源页相同的用户权限位（`*ptep & PTE_USER`）映射到 `to`；
  - 源页的引用计数与内容不被修改。
- 父进程未映射的页，在子进程中同样保持未映射。
- 成功返回 0；中间页表分配、物理页分配或 `page_insert` 失败时返回负错误码，且不泄漏已分配的新页。

**Requirements**:
- 源页通过 `pte2page + page2kva` 访问，目标页通过 `alloc_page + page2kva` 访问，整页 `memcpy` `PGSIZE` 字节。
- 若父进程某个二级页表不存在，应快速跳到下一个 `PTSIZE` 边界，而不是逐页空转。
- `page_insert` 失败时必须 `free_page` 回收刚分配的目标页。
- `share` 参数在本实验中不启用（直接复制）；不得因未使用而删除该参数或改变签名。

**Requirements（模块级）**:
- 对外语义：父进程调用 fork 得到子进程 pid，子进程从 fork 返回 0；双方此后独立运行、独立调度、独立退出。
- 整条链路必须同时复制「看得见的地址空间」与「运行所需的上下文」：只复制页表而没有正确的 trapframe、内核栈、进程关系，不算完成。
- 关键约束应能对应到可观察结果：`test_lab5_process_create` 通过、`make grade` 中 fork/copy 相关用例通过、子进程修改自己的内存不影响父进程。
````
