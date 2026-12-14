#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 challenge1 FIFO YOUR CODE
/* ==================== 开始改代码 ==================== */
/*
 * FIFO（先来先服务，FCFS）非抢占调度模块
 *
 * 通过 fifo_sched_class 接入统一调度框架：
 *  - 可运行进程按「到达顺序」挂在 rq->run_list 循环链表（队尾入队、队首出队）；
 *  - 非抢占：fifo_proc_tick 不消耗时间片，进程一直运行到自行阻塞 / 退出 / 让出 CPU。
 *
 * 特点：实现最简单、公平（按到达顺序），但会出现「队头效应」——一个长作业
 *       挡在队首时，后面的短作业全部无法运行（响应/平均等待时间差）。
 */

static void
fifo_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));          // 空循环链表
    rq->proc_num = 0;                    // 尚无任何可运行进程
    rq->max_time_slice = MAX_TIME_SLICE; // 与 sched.h 默认值一致（FIFO 不实际使用）
}

static void
fifo_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    list_add_before(&(rq->run_list), &(proc->run_link)); // 插入队尾
    proc->rq = rq;
    rq->proc_num++;
}

static void
fifo_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    rq->proc_num--;
}

static struct proc_struct *
fifo_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list)); // 队首（最早到达）
    if (le != &(rq->run_list))
    {
        return le2proc(le, run_link);
    }
    return NULL;
}

/*
 * fifo_proc_tick - 非抢占：故意不消耗时间片、不置 need_resched，
 * 因此时钟中断不会抢占当前进程，它一直运行到阻塞 / 退出 / 主动 yield。
 */
static void
fifo_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
}

struct sched_class fifo_sched_class = {
    .name = "FIFO_scheduler",
    .init = fifo_init,
    .enqueue = fifo_enqueue,
    .dequeue = fifo_dequeue,
    .pick_next = fifo_pick_next,
    .proc_tick = fifo_proc_tick,
};
/* ==================== 改代码结束 ==================== */
