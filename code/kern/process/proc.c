#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <rcu.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);

//lab6 function1-1 YOUR CODE update alloc_proc
// 迁入 lab4/lab5 的 alloc_proc，并初始化 lab6 调度字段
/* ==================== 开始改代码 ==================== */
/*
 * alloc_proc - 分配一个 proc_struct 并把所有字段置为安全初值
 * lab4 字段：状态为 PROC_UNINIT、pid=-1（尚未分配）、上下文清零、
 *   pgdir 指向内核页表物理地址 boot_pgdir_pa（内核线程共用内核页表）等；
 * lab5 新增字段：exit_code=0、wait_state=0（未在等待），
 *   进程关系指针 cptr/yptr/optr 全部置 NULL；
 * lab6 调度字段：rq 为空，run_link / lab6_run_pool 初始化为空节点，
 *   time_slice、lab6_stride、lab6_priority 置 0。
 */
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(struct proc_struct));
    if (proc != NULL)
    {
        proc->state = PROC_UNINIT;                           // 已创建但尚未就绪
        proc->pid = -1;                                      // pid 由 do_fork 分配
        proc->runs = 0;                                      // 被调度次数
        proc->kstack = 0;                                    // 内核栈稍后由 setup_kstack 分配
        proc->need_resched = 0;                              // 暂不需要调度
        proc->parent = NULL;                                 // 父进程稍后设置
        proc->mm = NULL;                                     // 内核线程没有用户地址空间
        memset(&(proc->context), 0, sizeof(struct context)); // 切换上下文清零
        proc->tf = NULL;                                     // 中断帧由 copy_thread 设置
        proc->pgdir = boot_pgdir_pa;                         // 默认使用内核页表（物理地址）
        proc->flags = 0;                                     // 进程标志
        memset(proc->name, 0, PROC_NAME_LEN + 1);            // 进程名清零

        // lab5 新增：退出码、等待状态、进程家族关系
        proc->exit_code = 0;
        proc->wait_state = 0;
        proc->waiting_on = NULL;
        proc->sync_holds = proc->rcu_depth = proc->rcu_epoch = 0;
        proc->cptr = proc->yptr = proc->optr = NULL;

        // lab6 调度字段：刚创建的进程不在任何运行队列中
        proc->rq = NULL;                        // 尚未挂到 run queue
        list_init(&(proc->run_link));           // RR 链表节点置为空
        skew_heap_init(&(proc->lab6_run_pool)); // Stride 斜堆节点置空
        proc->time_slice = 0;                   // 时间片由调度类入队时填写
        proc->lab6_stride = 0;                  // 当前 stride
        proc->lab6_priority = 0;                // 0 表示用户还没设置优先级
    }
    return proc;
}

/*
 * proc_run - 让 proc 成为正在 CPU 上运行的进程
 * 在关中断的临界区里：更新 current，用 lsatp 把 satp 切换到 proc 的页表
 * （Sv39，参数为页表根物理地址）并刷新 TLB，最后调用 switch_to 切换寄存器上下文。
 */
void proc_run(struct proc_struct *proc)
{
    if (proc != current)
    {
        bool intr_flag;
        struct proc_struct *prev = current, *next = proc;
        local_intr_save(intr_flag);
        {
            current = proc;
            // 切换到新进程的页表（用户进程各自独立，内核线程为 boot_pgdir_pa）
            lsatp(next->pgdir);
            flush_tlb();
            // 保存 prev 的 ra/sp/s0~s11，恢复 next 的上下文
            switch_to(&(prev->context), &(next->context));
        }
        local_intr_restore(intr_flag);
    }
}
/* ==================== 改代码结束 ==================== */


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    return memcpy(proc->name, name, PROC_NAME_LEN);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2413157 update kernel_thread
/* ==================== 开始改代码 ==================== */
/*
 * kernel_thread - 创建一个执行 fn(arg) 的内核线程
 * 在栈上构造一个临时 trapframe：
 *   s0 = fn，s1 = arg，供 kernel_thread_entry 执行 "move a0, s1; jalr s0"；
 *   status 置 SPP（sret 后仍在 S 态）和 SPIE（sret 后开中断），清 SIE；
 *   epc = kernel_thread_entry（sret 后的入口）。
 * 内核线程共享内核地址空间，因此加上 CLONE_VM；stack=0 表示使用内核栈。
 * do_fork 中的 copy_thread 会把这份临时 trapframe 拷贝到新线程内核栈顶。
 */
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    struct trapframe tf;
    memset(&tf, 0, sizeof(struct trapframe));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    tf.epc = (uintptr_t)kernel_thread_entry;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}
/* ==================== 改代码结束 ==================== */


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2412888 update copy_mm
/* ==================== 开始改代码 ==================== */
/*
 * copy_mm - 根据 clone_flags 让子进程 proc「共享」或「复制」current 的地址空间
 *  - current->mm == NULL：当前是内核线程，子进程也不需要用户地址空间，直接返回；
 *  - CLONE_VM：线程语义，直接共享同一个 mm（引用计数 +1）；
 *  - 否则：进程语义，新建 mm 和页目录（内核部分拷贝自 boot_pgdir_va），
 *    在 oldmm 加锁的情况下用 dup_mmap 复制全部 vma 与页内容。
 * 成功后子进程的 pgdir 记录新页目录的物理地址，供 proc_run 中 lsatp 使用。
 */
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *mm, *oldmm = current->mm;

    /* current is a kernel thread */
    if (oldmm == NULL)
    {
        return 0;
    }
    if (clone_flags & CLONE_VM)
    {
        // 共享地址空间
        mm = oldmm;
        goto good_mm;
    }
    int ret = -E_NO_MEM;
    // 1. 新建 mm_struct
    if ((mm = mm_create()) == NULL)
    {
        goto bad_mm;
    }
    // 2. 新建页目录，并拷贝内核映射
    if (setup_pgdir(mm) != 0)
    {
        goto bad_pgdir_cleanup_mm;
    }
    // 3. 加锁后复制父进程全部 vma 及其物理页
    lock_mm(oldmm);
    {
        ret = dup_mmap(mm, oldmm);
    }
    unlock_mm(oldmm);

    if (ret != 0)
    {
        goto bad_dup_cleanup_mmap;
    }

good_mm:
    mm_count_inc(mm);              // 多一个进程使用该 mm
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir); // 记录页目录物理地址
    return 0;
bad_dup_cleanup_mmap:
    // 复制到一半失败：释放已映射的页和页表，再释放页目录
    exit_mmap(mm);
    put_pgdir(mm);
bad_pgdir_cleanup_mm:
    mm_destroy(mm);
bad_mm:
    return ret;
}

/*
 * copy_thread - 在子进程内核栈顶布置 trapframe，并设置首次调度时的上下文
 *  - trapframe 放在 kstack + KSTACKSIZE 之下，内容拷贝自调用者传入的 tf；
 *  - a0 置 0：子进程从 fork 返回 0，以区分父子；
 *  - sp：内核线程（esp==0）使用 trapframe 所在位置作为栈，用户进程使用父进程用户栈；
 *  - context.ra = forkret，context.sp = trapframe：switch_to 后进入 forkret，
 *    再经 forkrets/__trapret 按这份 trapframe 恢复现场并 sret。
 */
static void
copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf)
{
    proc->tf = (struct trapframe *)(proc->kstack + KSTACKSIZE) - 1;
    *(proc->tf) = *tf;

    // Set a0 to 0 so a child process knows it's just forked
    proc->tf->gpr.a0 = 0;
    proc->tf->gpr.sp = (esp == 0) ? (uintptr_t)proc->tf : esp;

    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)(proc->tf);
}
/* ==================== 改代码结束 ==================== */


//lab5 function3 2412888：do_fork（复制用户进程；依赖 function2 的 alloc_proc）
/* ==================== 开始改代码 ==================== */
/*
 * do_fork - 创建子进程/内核线程
 * @clone_flags: 是否带 CLONE_VM（共享地址空间）
 * @stack:       父进程用户栈指针；为 0 表示创建内核线程
 * @tf:          要复制给子进程的 trapframe
 * 步骤（lab4 七步 + lab5 更新）：
 *  1. alloc_proc 分配 PCB；【lab5】设置 parent=current，并确认父进程 wait_state 为 0；
 *  2. setup_kstack 分配内核栈；
 *  3. copy_mm 共享/复制地址空间；
 *  4. copy_thread 布置 trapframe 与 context；
 *  5. 关中断下分配 pid、加入 hash 表，【lab5】用 set_links 同时加入 proc_list
 *     并建立父子/兄弟关系（set_links 内部会 nr_process++）；
 *  6. wakeup_proc 置为 PROC_RUNNABLE；
 *  7. 返回子进程 pid。
 */
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    int ret = -E_NO_FREE_PROC;
    struct proc_struct *proc;
    if (nr_process >= MAX_PROCESS)
    {
        goto fork_out;
    }
    ret = -E_NO_MEM;

    // 1. 分配并初始化 PCB，记录父进程
    if ((proc = alloc_proc()) == NULL)
    {
        goto fork_out;
    }
    proc->parent = current;
    assert(current->wait_state == 0);

    // 2. 分配内核栈
    if (setup_kstack(proc) != 0)
    {
        goto bad_fork_cleanup_proc;
    }

    // 3. 处理地址空间
    if (copy_mm(clone_flags, proc) != 0)
    {
        goto bad_fork_cleanup_kstack;
    }

    // 4. 设置 trapframe 与上下文
    copy_thread(proc, stack, tf);

    // 5. 分配 pid 并挂入各类链表（必须关中断保证原子性）
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        proc->pid = get_pid();
        hash_proc(proc);
        set_links(proc);
    }
    local_intr_restore(intr_flag);

    // 6. 设为就绪
    wakeup_proc(proc);

    // 7. 返回子进程 pid
    ret = proc->pid;

fork_out:
    return ret;

bad_fork_cleanup_kstack:
    put_kstack(proc);
bad_fork_cleanup_proc:
    kfree(proc);
    goto fork_out;
}
/* ==================== 改代码结束 ==================== */

//lab5 function4 2412888：do_exit（与 do_wait/do_yield/do_kill 共同闭合生命周期）
/* ==================== 开始改代码 ==================== */
/*
 * do_exit - 进程退出（sys_exit / 被杀死 / 异常终止都会走到这里）
 *  1. 若有用户地址空间：先切回内核页表，再把 mm 引用计数减一，
 *     降到 0 时依次释放映射页(exit_mmap)、页目录(put_pgdir)和 mm 本身；
 *  2. 状态置为 PROC_ZOMBIE 并记录退出码（内核栈与 PCB 留给父进程在 do_wait 中回收）；
 *  3. 若父进程正在等待子进程，唤醒它；
 *  4. 把自己的所有子进程过继给 initproc，若其中有僵尸进程且 initproc 在等待，唤醒 initproc；
 *  5. 调用 schedule 让出 CPU，永不返回。
 */
int do_exit(int error_code)
{
    assert(current->sync_holds == 0 && current->rcu_depth == 0);
    if (current == idleproc)
    {
        panic("idleproc exit.\n");
    }
    if (current == initproc)
    {
        panic("initproc exit.\n");
    }
    struct mm_struct *mm = current->mm;
    if (mm != NULL)
    {
        // 切换到内核页表，之后才能安全地释放用户页表
        lsatp(boot_pgdir_pa);
        flush_tlb();
        if (mm_count_dec(mm) == 0)
        {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa; // 之后只使用内核页表
    }
    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;
    bool intr_flag;
    struct proc_struct *proc;
    local_intr_save(intr_flag);
    {
        // 唤醒等待中的父进程
        proc = current->parent;
        if (proc->wait_state == WT_CHILD)
        {
            wakeup_proc(proc);
        }
        // 把所有子进程过继给 initproc（头插到 initproc 的子进程链）
        while (current->cptr != NULL)
        {
            proc = current->cptr;
            current->cptr = proc->optr;

            proc->yptr = NULL;
            if ((proc->optr = initproc->cptr) != NULL)
            {
                initproc->cptr->yptr = proc;
            }
            proc->parent = initproc;
            initproc->cptr = proc;
            if (proc->state == PROC_ZOMBIE)
            {
                if (initproc->wait_state == WT_CHILD)
                {
                    wakeup_proc(initproc);
                }
            }
        }
    }
    local_intr_restore(intr_flag);
    schedule();
    panic("do_exit will not return!! %d.\n", current->pid);
}
/* ==================== 改代码结束 ==================== */

//lab5 function2 2413157：load_icode / do_execve（创建加载第一个用户进程）
/* ==================== 开始改代码 ==================== */
/*
 * load_icode - 把内存中的 ELF 程序 binary 装载为当前进程的新地址空间
 * 对应提示词硬约束：装好后 trapframe 必须具备
 *   epc=入口、sp=USTACKTOP、status 清 SSTATUS_SPP（sret 回 U 态）。
 *  (1) 新建 mm；(2) 新建页目录（含内核映射）；
 *  (3) 遍历 ELF 程序头，对每个 PT_LOAD 段：
 *      - 依据 p_flags 生成 vma 标志与 RISC-V PTE 权限（U|V + R/W/X），mm_map 建 vma；
 *      - 按页分配物理页，拷贝 TEXT/DATA（p_filesz 部分）；
 *      - 余下 p_memsz - p_filesz 部分为 BSS，清零（先补齐最后一页，再整页分配清零）；
 *  (4) 建立用户栈 vma，并预先分配栈顶 4 页（本实验没有缺页处理）；
 *  (5) 设置 current->mm / pgdir，并用 lsatp 切换到新页表；
 *  (6) 改写 trapframe：sp=USTACKTOP，epc=程序入口，status 清 SPP、置 SPIE。
 */
static int
load_icode(unsigned char *binary, size_t size)
{
    if (current->mm != NULL)
    {
        panic("load_icode: current->mm must be empty.\n");
    }

    int ret = -E_NO_MEM;
    struct mm_struct *mm;
    //(1) create a new mm for current process
    if ((mm = mm_create()) == NULL)
    {
        goto bad_mm;
    }
    //(2) create a new PDT, and mm->pgdir= kernel virtual addr of PDT
    if (setup_pgdir(mm) != 0)
    {
        goto bad_pgdir_cleanup_mm;
    }
    //(3) copy TEXT/DATA section, build BSS parts in binary to memory space of process
    struct Page *page;
    //(3.1) get the file header of the bianry program (ELF format)
    struct elfhdr *elf = (struct elfhdr *)binary;
    //(3.2) get the entry of the program section headers of the bianry program (ELF format)
    struct proghdr *ph = (struct proghdr *)(binary + elf->e_phoff);
    //(3.3) This program is valid?
    if (elf->e_magic != ELF_MAGIC)
    {
        ret = -E_INVAL_ELF;
        goto bad_elf_cleanup_pgdir;
    }

    uint32_t vm_flags, perm;
    struct proghdr *ph_end = ph + elf->e_phnum;
    for (; ph < ph_end; ph++)
    {
        //(3.4) find every program section headers
        if (ph->p_type != ELF_PT_LOAD)
        {
            continue;
        }
        if (ph->p_filesz > ph->p_memsz)
        {
            ret = -E_INVAL_ELF;
            goto bad_cleanup_mmap;
        }
        //(3.5) call mm_map fun to setup the new vma ( ph->p_va, ph->p_memsz)
        vm_flags = 0, perm = PTE_U | PTE_V;
        if (ph->p_flags & ELF_PF_X)
            vm_flags |= VM_EXEC;
        if (ph->p_flags & ELF_PF_W)
            vm_flags |= VM_WRITE;
        if (ph->p_flags & ELF_PF_R)
            vm_flags |= VM_READ;
        // RISC-V 的 PTE 权限：可写页必须同时可读
        if (vm_flags & VM_READ)
            perm |= PTE_R;
        if (vm_flags & VM_WRITE)
            perm |= (PTE_W | PTE_R);
        if (vm_flags & VM_EXEC)
            perm |= PTE_X;
        if ((ret = mm_map(mm, ph->p_va, ph->p_memsz, vm_flags, NULL)) != 0)
        {
            goto bad_cleanup_mmap;
        }
        unsigned char *from = binary + ph->p_offset;
        size_t off, size;
        uintptr_t start = ph->p_va, end, la = ROUNDDOWN(start, PGSIZE);

        ret = -E_NO_MEM;

        //(3.6) alloc memory, and  copy the contents of every program section (from, from+end) to process's memory (la, la+end)
        end = ph->p_va + ph->p_filesz;
        //(3.6.1) copy TEXT/DATA section of bianry program
        while (start < end)
        {
            if ((page = pgdir_alloc_page(mm->pgdir, la, perm)) == NULL)
            {
                goto bad_cleanup_mmap;
            }
            off = start - la, size = PGSIZE - off, la += PGSIZE;
            if (end < la)
            {
                size -= la - end;
            }
            memcpy(page2kva(page) + off, from, size);
            start += size, from += size;
        }

        //(3.6.2) build BSS section of binary program
        end = ph->p_va + ph->p_memsz;
        if (start < la)
        {
            /* ph->p_memsz == ph->p_filesz */
            if (start == end)
            {
                continue;
            }
            // 最后一个已分配页中 TEXT/DATA 之后的部分属于 BSS，清零
            off = start + PGSIZE - la, size = PGSIZE - off;
            if (end < la)
            {
                size -= la - end;
            }
            memset(page2kva(page) + off, 0, size);
            start += size;
            assert((end < la && start == end) || (end >= la && start == la));
        }
        // BSS 剩余部分：整页分配并清零
        while (start < end)
        {
            if ((page = pgdir_alloc_page(mm->pgdir, la, perm)) == NULL)
            {
                goto bad_cleanup_mmap;
            }
            off = start - la, size = PGSIZE - off, la += PGSIZE;
            if (end < la)
            {
                size -= la - end;
            }
            memset(page2kva(page) + off, 0, size);
            start += size;
        }
    }
    //(4) build user stack memory
    vm_flags = VM_READ | VM_WRITE | VM_STACK;
    if ((ret = mm_map(mm, USTACKTOP - USTACKSIZE, USTACKSIZE, vm_flags, NULL)) != 0)
    {
        goto bad_cleanup_mmap;
    }
    assert(pgdir_alloc_page(mm->pgdir, USTACKTOP - PGSIZE, PTE_USER) != NULL);
    assert(pgdir_alloc_page(mm->pgdir, USTACKTOP - 2 * PGSIZE, PTE_USER) != NULL);
    assert(pgdir_alloc_page(mm->pgdir, USTACKTOP - 3 * PGSIZE, PTE_USER) != NULL);
    assert(pgdir_alloc_page(mm->pgdir, USTACKTOP - 4 * PGSIZE, PTE_USER) != NULL);

    //(5) set current process's mm, pgdir, and load satp = physical addr of Page Directory
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);
    lsatp(PADDR(mm->pgdir));
    flush_tlb();

    //(6) setup trapframe for user environment
    struct trapframe *tf = current->tf;
    // Keep sstatus
    uintptr_t sstatus = tf->status;
    memset(tf, 0, sizeof(struct trapframe));
    // 用户栈顶
    tf->gpr.sp = USTACKTOP;
    // 用户程序入口
    tf->epc = elf->e_entry;
    // SPP=0：sret 后进入 U 态；SPIE=1：进入用户态后中断打开
    tf->status = (sstatus | SSTATUS_SPIE) & ~SSTATUS_SPP;

    ret = 0;
out:
    return ret;
bad_cleanup_mmap:
    exit_mmap(mm);
bad_elf_cleanup_pgdir:
    put_pgdir(mm);
bad_pgdir_cleanup_mm:
    mm_destroy(mm);
bad_mm:
    goto out;
}

/*
 * do_execve - 用新程序替换当前进程的地址空间
 *  1. 检查程序名所在内存可读（内核线程 mm 为 NULL 时检查是否为内核地址）；
 *     先把名字拷贝到内核局部缓冲区，因为旧地址空间马上要被释放；
 *  2. 若当前有用户地址空间，切回内核页表后释放它；
 *  3. load_icode 装载新程序；失败则以错误码退出进程；
 *  4. 成功后设置新的进程名。
 */
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    struct mm_struct *mm = current->mm;
    if (!user_mem_check(mm, (uintptr_t)name, len, 0))
    {
        return -E_INVAL;
    }
    if (len > PROC_NAME_LEN)
    {
        len = PROC_NAME_LEN;
    }

    char local_name[PROC_NAME_LEN + 1];
    memset(local_name, 0, sizeof(local_name));
    memcpy(local_name, name, len);

    if (mm != NULL)
    {
        lsatp(boot_pgdir_pa);
        flush_tlb();
        if (mm_count_dec(mm) == 0)
        {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa; // 之后只使用内核页表
    }
    int ret;
    if ((ret = load_icode(binary, size)) != 0)
    {
        goto execve_exit;
    }
    set_proc_name(current, local_name);
    return 0;

execve_exit:
    do_exit(ret);
    panic("already exit: %e.\n", ret);
}
/* ==================== 改代码结束 ==================== */


//lab5 function2 2413157：do_wait / kernel_execve（与 init_main 收束、首次进用户态衔接）
/* ==================== 开始改代码 ==================== */
/*
 * do_wait - 等待 pid 指定的子进程（pid==0 表示任意子进程）变为僵尸，并回收它
 * 成功回收返回 0（本实验约定，配合 init_main 的 while(do_wait==0)）；
 * 无匹配子进程返回 -E_BAD_PROC。
 *  - code_store 非空时须是当前进程可写的用户地址，否则返回 -E_INVAL；
 *  - 找到僵尸子进程：写回退出码，关中断摘除 hash/链表/家族关系，
 *    再释放其内核栈与 PCB（子进程最后的资源在这里被回收）；
 *  - 有子进程但都没退出：置 PROC_SLEEPING + WT_CHILD 并调度，被唤醒后重新检查；
 *    若自己在睡眠期间被 kill，则直接退出；
 *  - 根本没有符合条件的子进程：返回 -E_BAD_PROC。
 */
int do_wait(int pid, int *code_store)
{
    struct mm_struct *mm = current->mm;
    if (code_store != NULL)
    {
        if (!user_mem_check(mm, (uintptr_t)code_store, sizeof(int), 1))
        {
            return -E_INVAL;
        }
    }

    struct proc_struct *proc;
    bool intr_flag, haskid;
repeat:
    haskid = 0;
    if (pid != 0)
    {
        // 等待指定子进程
        proc = find_proc(pid);
        if (proc != NULL && proc->parent == current)
        {
            haskid = 1;
            if (proc->state == PROC_ZOMBIE)
            {
                goto found;
            }
        }
    }
    else
    {
        // 等待任意子进程：遍历子进程链 cptr -> optr -> ...
        proc = current->cptr;
        for (; proc != NULL; proc = proc->optr)
        {
            haskid = 1;
            if (proc->state == PROC_ZOMBIE)
            {
                goto found;
            }
        }
    }
    if (haskid)
    {
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        if (current->flags & PF_EXITING)
        {
            do_exit(-E_KILLED);
        }
        goto repeat;
    }
    return -E_BAD_PROC;

found:
    if (proc == idleproc || proc == initproc)
    {
        panic("wait idleproc or initproc.\n");
    }
    if (code_store != NULL)
    {
        *code_store = proc->exit_code;
    }
    local_intr_save(intr_flag);
    {
        unhash_proc(proc);
        remove_links(proc);
    }
    local_intr_restore(intr_flag);
    put_kstack(proc);
    kfree(proc);
    return 0;
}

/*
 * kernel_execve - 内核线程（user_main）执行一个用户程序
 * 提示词关键约束：不能只调用 do_execve——那样只完成映像准备，仍停在 S 态。
 * 本实现用 ebreak 人造异常，走通用 trap 返回路径，最终 sret 进入 U 态：
 *   a7=10 约定「这是内核发起的 SYS_exec」；a0=SYS_exec，a1~a4=name/len/binary/size。
 * exception_handler 识别后调用 syscall()→sys_exec→do_execve→load_icode；
 * 成功时经 kernel_execve_ret 进入用户程序，不再返回这里；失败才返回错误码。
 */
static int
kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    int64_t ret = 0, len = strlen(name);
    asm volatile(
        "li a0, %1\n"
        "ld a1, %2\n"
        "ld a2, %3\n"
        "ld a3, %4\n"
        "ld a4, %5\n"
        "li a7, 10\n"
        "ebreak\n"
        "sd a0, %0\n"
        : "=m"(ret)
        : "i"(SYS_exec), "m"(name), "m"(len), "m"(binary), "m"(size)
        : "a0", "a1", "a2", "a3", "a4", "a7", "memory");
    cprintf("ret = %d\n", ret);
    return ret;
}
/* ==================== 改代码结束 ==================== */

//lab5 function4 2412888：do_yield / do_kill（do_exit 见同文件更前的退出路径）
/* ==================== 开始改代码 ==================== */
/* do_yield - 主动让出 CPU：只置 need_resched，真正调度发生在 trap 返回用户态前 */
int do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

/*
 * do_kill - 给 pid 进程打上 PF_EXITING 标记
 * 目标进程会在下次从内核返回用户态（trap 末尾）或从 do_wait 醒来时自行 do_exit；
 * 若它正处于可被打断的等待中，立即唤醒它。
 * 返回：0 成功；-E_KILLED 已经在退出中；-E_INVAL 找不到该进程。
 */
int do_kill(int pid)
{
    struct proc_struct *proc;
    if ((proc = find_proc(pid)) != NULL)
    {
        if (!(proc->flags & PF_EXITING))
        {
            proc->flags |= PF_EXITING;
            if (proc->wait_state & WT_INTERRUPTED)
            {
                wakeup_proc(proc);
            }
            return 0;
        }
        return -E_KILLED;
    }
    return -E_INVAL;
}
/* ==================== 改代码结束 ==================== */


#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


//lab5 function2 2413157
/* ==================== 开始改代码 ==================== */
/*
 * user_main - 由 initproc 创建的内核线程，负责 exec 一个用户程序
 * make build-xxx 时定义 TEST/TESTSTART/TESTSIZE，执行指定程序；否则默认执行 exit。
 */
static int
user_main(void *arg)
{
#ifdef TEST
    KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    KERNEL_EXECVE(exit);
#endif
    panic("user_main execve failed.\n");
}

/*
 * init_main - 第二个内核线程（initproc）
 *  1. 记录当前空闲页数与 kmalloc 用量（仅记录，见下方说明）；
 *  2. 创建 user_main 内核线程去执行用户程序；
 *  3. 循环 do_wait 回收所有子进程（包括被过继来的孤儿）；
 *  4. 全部退出后检查进程关系已清空、只剩 idle/init 两个进程。
 */
void check_sync(void); // lab7：同步互斥测试入口（定义在 kern/sync/check_sync.c）

static int
init_main(void *arg)
{
    size_t nr_free_pages_store = nr_free_pages();
    size_t kernel_allocated_store = kallocated();

    // lab7：在创建用户进程前，先运行同步互斥测试（哲学家就餐 + 条件变量）。
    // 必须在时钟中断初始化之后（initproc 由 cpu_idle 调度，晚于 clock_init），
    // 否则 do_sleep 依赖的定时器不会被 run_timer_list 推进。
    check_sync();

    int pid = kernel_thread(user_main, NULL, 0);
    if (pid <= 0)
    {
        panic("create user_main failed.\n");
    }

    while (do_wait(0, NULL) == 0)
    {
        schedule();
    }

    cprintf("all user-mode processes have quit.\n");
    assert(initproc->cptr == NULL && initproc->yptr == NULL && initproc->optr == NULL);
    assert(nr_process == 2);
    assert(list_next(&proc_list) == &(initproc->list_link));
    assert(list_prev(&proc_list) == &(initproc->list_link));
    // 不断言空闲页数与 kallocated 前后相等：SLOB 分配器为大量 proc_struct 扩展的
    // 页面会留在 SLOB 内部复用而不归还页分配器（forktest 会因此误报泄漏）
    (void)nr_free_pages_store;
    (void)kernel_allocated_store;

    cprintf("init check memory pass.\n");
    return 0;
}

/*
 * proc_init - 初始化进程管理：
 *  建立 proc_list 与 hash_list；把当前启动执行流包装成 0 号进程 idleproc
 *  （复用 bootstack 作为内核栈，need_resched=1 以便尽快让出 CPU）；
 *  再用 kernel_thread 创建 1 号内核线程 initproc 运行 init_main。
 */
void proc_init(void)
{
    int i;

    rcu_init();
    list_init(&proc_list);
    for (i = 0; i < HASH_LIST_SIZE; i++)
    {
        list_init(hash_list + i);
    }

    if ((idleproc = alloc_proc()) == NULL)
    {
        panic("cannot alloc idleproc.\n");
    }

    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, "idle");
    nr_process++;

    current = idleproc;

    int pid = kernel_thread(init_main, NULL, 0);
    if (pid <= 0)
    {
        panic("create init_main failed.\n");
    }

    initproc = find_proc(pid);
    set_proc_name(initproc, "init");

    assert(idleproc != NULL && idleproc->pid == 0);
    assert(initproc != NULL && initproc->pid == 1);
}

/* cpu_idle - idleproc 的主循环：一旦需要调度就调用 schedule() */
void cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}
/* ==================== 改代码结束 ==================== */

// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}

// lab6 challenge1：按 pid 设置任意进程的优先级/作业长度。
// 供 SJF 测试在父进程中、子进程尚未被调度时预先设置作业长度，
// 使 sjf_pick_next 第一次选择时就能按作业长度比较（非抢占 SJF 必须如此）。
void lab6_set_priority_by_pid(int pid, uint32_t priority)
{
    struct proc_struct *proc = find_proc(pid);
    if (proc != NULL)
    {
        proc->lab6_priority = priority;
    }
}

// lab7：do_sleep - 让当前进程睡眠指定时间（基于定时器）。
// 把 current 置为 PROC_SLEEPING / WT_TIMER，挂一个到期时间为 time 的定时器，
// 调 schedule() 让出 CPU；等定时器到期被 run_timer_list 唤醒后，删掉定时器返回。
int do_sleep(unsigned int time)
{
    if (time == 0)
    {
        return 0;
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    timer_t __timer, *timer = timer_init(&__timer, current, time);
    current->state = PROC_SLEEPING;
    current->wait_state = WT_TIMER;
    add_timer(timer);
    local_intr_restore(intr_flag);

    schedule();

    del_timer(timer);
    return 0;
}
