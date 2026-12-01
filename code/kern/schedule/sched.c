#include <list.h>
#include <sync.h>
#include <proc.h>
#include <sched.h>
#include <assert.h>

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
        }
        else
        {
            warn("wakeup runnable process.\n");
        }
    }
    local_intr_restore(intr_flag);
}

//lab4 请补充你在lab4中的代码 2413157
/* ==================== 开始改代码 ==================== */
/*
 * schedule - 简单的时间片轮转（FIFO）调度器
 * 在关中断临界区内依次完成：
 *  1. 清除 current->need_resched，表示本次调度请求已被处理；
 *  2. 从 current 的下一个进程开始（current 为 idleproc 时从链表头开始，
 *     因为 idleproc 不在 proc_list 中）环形扫描 proc_list，
 *     找到第一个 PROC_RUNNABLE 的进程；
 *  3. 一圈都找不到则退回 idleproc；
 *  4. 选中者 runs++，若不是 current 则调用 proc_run 完成切换。
 * wakeup_proc 已由 lab5 框架给出（同时清 wait_state），这里不再重复实现。
 */
void schedule(void)
{
    bool intr_flag;
    list_entry_t *le, *last;
    struct proc_struct *next = NULL;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        // 扫描起点：idleproc 不在链表中，从表头开始；否则从自身开始
        last = (current == idleproc) ? &proc_list : &(current->list_link);
        le = last;
        do
        {
            if ((le = list_next(le)) != &proc_list)
            {
                next = le2proc(le, list_link);
                if (next->state == PROC_RUNNABLE)
                {
                    break;
                }
            }
        } while (le != last);
        // 没有可运行进程（或扫到的不可运行），回退到 idleproc
        if (next == NULL || next->state != PROC_RUNNABLE)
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
