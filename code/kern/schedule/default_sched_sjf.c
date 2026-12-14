#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 challenge1 SJF YOUR CODE
/* ==================== 开始改代码 ==================== */
/*
 * SJF（最短作业优先，Shortest Job First）非抢占调度模块
 *
 * 通过 sjf_sched_class 接入统一调度框架：
 *  - 复用 proc->lab6_priority 作为「作业长度」（CPU burst 时间的估计值），
 *    值越小表示作业越短；挑战测试通过 lab6_set_priority_by_pid 在 fork 后、
 *    调度前设置，保证 pick_next 能在第一次选择时就比较作业长度；
 *  - sjf_pick_next 线性扫描 run_list，选出作业长度最小的可运行进程；
 *  - 非抢占：sjf_proc_tick 不消耗时间片，进程运行到阻塞 / 退出 / 让出 CPU。
 *
 * 特点：平均等待时间/周转时间优于 FIFO，但依赖「作业长度已知」，且长作业
 *       可能被不断到达的短作业饿死。
 */

static void
sjf_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void
sjf_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    list_add_before(&(rq->run_list), &(proc->run_link)); // 插入队尾（选择时再扫描）
    proc->rq = rq;
    rq->proc_num++;
}

static void
sjf_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    rq->proc_num--;
}

/*
 * sjf_pick_next - 线性扫描运行队列，返回作业长度（lab6_priority）最小的进程。
 * 多个进程作业长度相同时，保留链表中靠前（先到达）的进程，退化为 FIFO 顺序。
 */
static struct proc_struct *
sjf_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    if (le == &(rq->run_list))
    {
        return NULL; // 空队列
    }

    struct proc_struct *best = le2proc(le, run_link);
    while ((le = list_next(le)) != &(rq->run_list))
    {
        struct proc_struct *p = le2proc(le, run_link);
        if (p->lab6_priority < best->lab6_priority)
        {
            best = p;
        }
    }
    return best;
}

/* 非抢占：不消耗时间片、不置 need_resched */
static void
sjf_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
}

struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler",
    .init = sjf_init,
    .enqueue = sjf_enqueue,
    .dequeue = sjf_dequeue,
    .pick_next = sjf_pick_next,
    .proc_tick = sjf_proc_tick,
};
/* ==================== 改代码结束 ==================== */
