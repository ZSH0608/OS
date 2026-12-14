#include <defs.h>
#include <mmu.h>
#include <memlayout.h>
#include <clock.h>
#include <trap.h>
#include <riscv.h>
#include <stdio.h>
#include <assert.h>
#include <console.h>
#include <vmm.h>
#include <kdebug.h>
#include <unistd.h>
#include <syscall.h>
#include <error.h>
#include <sched.h>
#include <sync.h>
#include <sbi.h>
#include <proc.h>

#define TICK_NUM 100

static void print_ticks()
{
    cprintf("%d ticks\n", TICK_NUM);
#ifdef DEBUG_GRADE
    cprintf("End of Test.\n");
    panic("EOT: kernel seems ok.");
#endif
}

/* idt_init - initialize IDT to each of the entry points in kern/trap/vectors.S */
void idt_init(void)
{
    extern void __alltraps(void);
    /* Set sscratch register to 0, indicating to exception vector that we are
     * presently executing in the kernel */
    write_csr(sscratch, 0);
    /* Set the exception vector address */
    write_csr(stvec, &__alltraps);
    /* Allow kernel to access user memory */
    set_csr(sstatus, SSTATUS_SUM);
}

/* trap_in_kernel - test if trap happened in kernel */
bool trap_in_kernel(struct trapframe *tf)
{
    return (tf->status & SSTATUS_SPP) != 0;
}

void print_trapframe(struct trapframe *tf)
{
    cprintf("trapframe at %p\n", tf);
    print_regs(&tf->gpr);
    cprintf("  status   0x%08x\n", tf->status);
    cprintf("  epc      0x%08x\n", tf->epc);
    cprintf("  tval 0x%08x\n", tf->tval);
    cprintf("  cause    0x%08x\n", tf->cause);
}

void print_regs(struct pushregs *gpr)
{
    cprintf("  zero     0x%08x\n", gpr->zero);
    cprintf("  ra       0x%08x\n", gpr->ra);
    cprintf("  sp       0x%08x\n", gpr->sp);
    cprintf("  gp       0x%08x\n", gpr->gp);
    cprintf("  tp       0x%08x\n", gpr->tp);
    cprintf("  t0       0x%08x\n", gpr->t0);
    cprintf("  t1       0x%08x\n", gpr->t1);
    cprintf("  t2       0x%08x\n", gpr->t2);
    cprintf("  s0       0x%08x\n", gpr->s0);
    cprintf("  s1       0x%08x\n", gpr->s1);
    cprintf("  a0       0x%08x\n", gpr->a0);
    cprintf("  a1       0x%08x\n", gpr->a1);
    cprintf("  a2       0x%08x\n", gpr->a2);
    cprintf("  a3       0x%08x\n", gpr->a3);
    cprintf("  a4       0x%08x\n", gpr->a4);
    cprintf("  a5       0x%08x\n", gpr->a5);
    cprintf("  a6       0x%08x\n", gpr->a6);
    cprintf("  a7       0x%08x\n", gpr->a7);
    cprintf("  s2       0x%08x\n", gpr->s2);
    cprintf("  s3       0x%08x\n", gpr->s3);
    cprintf("  s4       0x%08x\n", gpr->s4);
    cprintf("  s5       0x%08x\n", gpr->s5);
    cprintf("  s6       0x%08x\n", gpr->s6);
    cprintf("  s7       0x%08x\n", gpr->s7);
    cprintf("  s8       0x%08x\n", gpr->s8);
    cprintf("  s9       0x%08x\n", gpr->s9);
    cprintf("  s10      0x%08x\n", gpr->s10);
    cprintf("  s11      0x%08x\n", gpr->s11);
    cprintf("  t3       0x%08x\n", gpr->t3);
    cprintf("  t4       0x%08x\n", gpr->t4);
    cprintf("  t5       0x%08x\n", gpr->t5);
    cprintf("  t6       0x%08x\n", gpr->t6);
}

extern struct mm_struct *check_mm_struct;

//lab6 function1-2 YOUR CODE update interrupt_handler
/* ==================== 开始改代码 ==================== */
/*
 * interrupt_handler - 处理中断（scause 最高位为 1）
 * Lab6 更新点：IRQ_S_TIMER 不再在中断里写死“每 100 次置 need_resched”，
 * 而是把每一个时钟节拍交给 sched_class_proc_tick(current)，由当前调度类
 * （RR 或 Stride）自行更新 time_slice / need_resched。
 * 其他中断分支保持 lab3/lab5 语义不变。
 */
void interrupt_handler(struct trapframe *tf)
{
    intptr_t cause = (tf->cause << 1) >> 1; // 抹掉最高位的「中断」标志
    switch (cause)
    {
    case IRQ_U_SOFT:
        cprintf("User software interrupt\n");
        break;
    case IRQ_S_SOFT:
        cprintf("Supervisor software interrupt\n");
        break;
    case IRQ_H_SOFT:
        cprintf("Hypervisor software interrupt\n");
        break;
    case IRQ_M_SOFT:
        cprintf("Machine software interrupt\n");
        break;
    case IRQ_U_TIMER:
        cprintf("User timer interrupt\n");
        break;
    case IRQ_S_TIMER:
        // 重新设置下一次时钟事件，保证时钟中断可持续触发
        clock_set_next_event();
        // 更新全局时钟计数（sys_gettime / 测试依赖）
        ticks++;
        // lab7：把节拍交给 run_timer_list，它先处理到期定时器（唤醒 do_sleep 的进程），
        // 再交给当前调度类 proc_tick 消耗时间片 / 置 need_resched。
        run_timer_list();
        break;
    case IRQ_H_TIMER:
        cprintf("Hypervisor timer interrupt\n");
        break;
    case IRQ_M_TIMER:
        cprintf("Machine timer interrupt\n");
        break;
    case IRQ_U_EXT:
        cprintf("User external interrupt\n");
        break;
    case IRQ_S_EXT:
        cprintf("Supervisor external interrupt\n");
        break;
    case IRQ_H_EXT:
        cprintf("Hypervisor external interrupt\n");
        break;
    case IRQ_M_EXT:
        cprintf("Machine external interrupt\n");
        break;
    default:
        print_trapframe(tf);
        break;
    }
}
/* ==================== 改代码结束 ==================== */

/* ==================== 开始改代码 ==================== */
void kernel_execve_ret(struct trapframe *tf, uintptr_t kstacktop);

/*
 * fatal_fault - 处理无法恢复的异常
 *  - 来自用户态：说明用户程序访问了非法地址/执行了非法指令，
 *    打印原因后以 -E_KILLED 结束该进程，内核与其它进程继续运行；
 *  - 来自内核态：内核自身出错，打印现场后 panic。
 * 页异常交给 do_pgfault：合法 vma 里尚未映射的页按需分配并清零；
 * lab6 头文件没有 PTE_COW，不做写时复制，处理失败则按非法访问杀死进程。
 */
static void fatal_fault(struct trapframe *tf, const char *msg)
{
    if (!trap_in_kernel(tf) && current != NULL)
    {
        cprintf("%s: pid = %d, epc = 0x%08lx, tval = 0x%08lx, killed by kernel.\n",
                msg, current->pid, tf->epc, tf->tval);
        do_exit(-E_KILLED);
    }
    print_trapframe(tf);
    panic("%s in kernel.\n", msg);
}

/*
 * exception_handler - 处理异常（scause 最高位为 0）
 * 用户态系统调用相关的两条路径：
 *  1. CAUSE_USER_ECALL：用户程序执行 ecall。sepc 指向 ecall 本身，
 *     必须先 epc += 4，否则 sret 回去会再次执行同一条 ecall；随后调用
 *     syscall() 按 a0 中的编号分发，返回值由 syscall() 写回 tf->gpr.a0。
 *  2. CAUSE_BREAKPOINT 且 a7 == 10：内核线程通过 kernel_execve 用 ebreak
 *     "模拟"一次 SYS_exec（内核态无法用 ecall 陷入自身）。同样跳过 ebreak
 *     （4 字节非压缩指令）后调用 syscall()，成功后用 kernel_execve_ret 把
 *     trapframe 挪到内核栈顶并以用户态身份 sret 进入新程序。
 */
void exception_handler(struct trapframe *tf)
{
    switch (tf->cause)
    {
    case CAUSE_MISALIGNED_FETCH:
        fatal_fault(tf, "Instruction address misaligned");
        break;
    case CAUSE_FETCH_ACCESS:
        fatal_fault(tf, "Instruction access fault");
        break;
    case CAUSE_ILLEGAL_INSTRUCTION:
        fatal_fault(tf, "Illegal instruction");
        break;
    case CAUSE_BREAKPOINT:
        cprintf("Breakpoint\n");
        if (tf->gpr.a7 == 10)
        {
            // kernel_execve 发起的 SYS_exec：跳过 ebreak 后转入系统调用分发
            tf->epc += 4;
            syscall();
            // 执行成功：把新的用户态 trapframe 搬到内核栈顶并返回用户态（不返回）
            kernel_execve_ret(tf, current->kstack + KSTACKSIZE);
        }
        break;
    case CAUSE_MISALIGNED_LOAD:
        fatal_fault(tf, "Load address misaligned");
        break;
    case CAUSE_LOAD_ACCESS:
        fatal_fault(tf, "Load access fault");
        break;
    case CAUSE_MISALIGNED_STORE:
        fatal_fault(tf, "AMO address misaligned");
        break;
    case CAUSE_STORE_ACCESS:
        fatal_fault(tf, "Store/AMO access fault");
        break;
    case CAUSE_USER_ECALL:
        // 用户态系统调用：先越过 ecall，再分发
        tf->epc += 4;
        syscall();
        break;
    case CAUSE_SUPERVISOR_ECALL:
        cprintf("Environment call from S-mode\n");
        tf->epc += 4;
        syscall();
        break;
    case CAUSE_HYPERVISOR_ECALL:
        cprintf("Environment call from H-mode\n");
        break;
    case CAUSE_MACHINE_ECALL:
        cprintf("Environment call from M-mode\n");
        break;
    case CAUSE_FETCH_PAGE_FAULT:
        if (do_pgfault(current->mm, tf->tval, 0) != 0)
        {
            fatal_fault(tf, "Instruction page fault");
        }
        break;
    case CAUSE_LOAD_PAGE_FAULT:
        if (do_pgfault(current->mm, tf->tval, 0) != 0)
        {
            fatal_fault(tf, "Load page fault");
        }
        break;
    case CAUSE_STORE_PAGE_FAULT:
        if (do_pgfault(current->mm, tf->tval, 1) != 0)
        {
            fatal_fault(tf, "Store/AMO page fault");
        }
        break;
    default:
        print_trapframe(tf);
        break;
    }
}
/* ==================== 改代码结束 ==================== */



static inline void trap_dispatch(struct trapframe *tf)
{
    if ((intptr_t)tf->cause < 0)
    {
        // interrupts
        interrupt_handler(tf);
    }
    else
    {
        // exceptions
        exception_handler(tf);
    }
}

/* *
 * trap - handles or dispatches an exception/interrupt. if and when trap() returns,
 * the code in kern/trap/trapentry.S restores the old CPU state saved in the
 * trapframe and then uses the iret instruction to return from the exception.
 * */
void trap(struct trapframe *tf)
{
    // dispatch based on what type of trap occurred
    //    cputs("some trap");
    if (current == NULL)
    {
        trap_dispatch(tf);
    }
    else
    {
        struct trapframe *otf = current->tf;
        current->tf = tf;

        bool in_kernel = trap_in_kernel(tf);

        trap_dispatch(tf);

        current->tf = otf;
        if (!in_kernel)
        {
            if (current->flags & PF_EXITING)
            {
                do_exit(-E_KILLED);
            }
            if (current->need_resched)
            {
                schedule();
            }
        }
    }
}
