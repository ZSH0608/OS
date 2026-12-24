#include <list.h>
#include <sync.h>
#include <proc.h>
#include <sched.h>
#include <stdio.h>
#include <assert.h>
#include <default_sched.h>

// the list of timer
static list_entry_t timer_list;

static struct sched_class *sched_class;

static struct run_queue *rq;

static inline void
sched_class_enqueue(struct proc_struct *proc)
{
    if (proc != idleproc)
    {
        sched_class->enqueue(rq, proc);
    }
}

static inline void
sched_class_dequeue(struct proc_struct *proc)
{
    sched_class->dequeue(rq, proc);
}

static inline struct proc_struct *
sched_class_pick_next(void)
{
    return sched_class->pick_next(rq);
}

/*
时钟中断到来后，判断当前进程该怎么处理，再决定是否调用当前调度类的 proc_tick。
*/
void sched_class_proc_tick(struct proc_struct *proc)
{
    if (proc != idleproc) //proc：要处理节拍的进程。时钟中断传来的就是 current。空闲进程。没有其他可运行进程时，CPU 运行它。
    {
        sched_class->proc_tick(rq, proc);//当前正在使用的调度类指针。它可以指向 RR 的 default_sched_class，也可以指向 Stride 的 stride_sched_class。
        //当前调度类的节拍处理函数。RR 对应 RR_proc_tick，Stride 对应 stride_proc_tick。
    }//如果当前进程不是空闲进程，就把运行队列和该进程交给当前算法的 proc_tick。
    else//如果当前进程是空闲进程，就不走普通时间片逻辑，而是直接执行：
    {
        proc->need_resched = 1;
    }
    //空闲进程每个时钟节拍都被标记为需要重新调度，这样一旦有别的进程变为可运行，cpu_idle 就能调用 schedule 把 CPU 交出去。
}

static struct run_queue __rq;

void sched_init(void)
{
    list_init(&timer_list);

    /* ==================== 开始改代码 ==================== */
    /*
     * 调度算法选择（编译时切换，challenge1 扩展）：
     * 通过 Makefile 的 DEFS 定义 USE_SCHED_* 宏选择要运行的调度类，重新 make 即可。
     *   USE_SCHED_RR     -> default_sched_class（功能模块二：RR）
     *   USE_SCHED_STRIDE -> stride_sched_class（功能模块三：Stride，默认）
     *   USE_SCHED_FIFO   -> fifo_sched_class（challenge1：FIFO）
     *   USE_SCHED_SJF    -> sjf_sched_class（challenge1：SJF）
     * 注入单元测试会分别直接调用各 sched_class 的接口，与这里的选择无关。
     */
#if defined(USE_SCHED_FIFO)
    sched_class = &fifo_sched_class;
#elif defined(USE_SCHED_SJF)
    sched_class = &sjf_sched_class;
#elif defined(USE_SCHED_RR)
    sched_class = &default_sched_class;
#else
    sched_class = &stride_sched_class;
#endif
    /* ==================== 改代码结束 ==================== */

    rq = &__rq;
    rq->max_time_slice = MAX_TIME_SLICE;
    sched_class->init(rq);

    cprintf("sched class: %s\n", sched_class->name);
}

void wakeup_proc(struct proc_struct *proc)
{
    assert(proc->state != PROC_ZOMBIE);
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        if (proc->state != PROC_RUNNABLE)
        {
            proc->state = PROC_RUNNABLE;
            proc->wait_state = 0;
            if (proc != current)
            {
                sched_class_enqueue(proc);
            }
        }
        else
        {
            warn("wakeup runnable process.\n");
        }
    }
    local_intr_restore(intr_flag);
}

//lab4 请补充你在lab4中的代码
/* ==================== 开始改代码 ==================== */
/*
 * schedule - 进程调度入口
 * 关中断后的步骤与 lab4/lab5 相同：清掉本次调度请求、选出下一个可运行进程、
 * runs++，若不是当前进程则 proc_run 切换。
 * 选进程不再扫描 proc_list，而是走本文件已有的 sched_class_*：
 *  1. current->need_resched 清零，表示这次请求已经处理；
 *  2. 若 current 仍是 PROC_RUNNABLE，用 sched_class_enqueue 放回运行队列
 *     （辅助函数会跳过 idleproc）；
 *  3. sched_class_pick_next 选出下一个进程，并用 sched_class_dequeue 移出队列；
 *  4. 队列为空则退回 idleproc；
 *  5. 选中者 runs++，不是 current 时调用 proc_run。
 */
void schedule(void)
{
    bool intr_flag;
    struct proc_struct *next;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        if (current->state == PROC_RUNNABLE)
        {
            sched_class_enqueue(current);
        }
        if ((next = sched_class_pick_next()) != NULL)
        {
            sched_class_dequeue(next);
        }
        if (next == NULL)
        {
            next = idleproc;
        }
        next->runs++;
        if (next != current)
        {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
/* ==================== 改代码结束 ==================== */
