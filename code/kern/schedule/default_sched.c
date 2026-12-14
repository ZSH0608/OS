#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 function2 YOUR CODE
/* ==================== 开始改代码 ==================== */
/*
 * Round Robin（时间片轮转）调度模块
 *
 * 通过 default_sched_class 接入统一调度框架：
 *  - 可运行进程挂在 rq->run_list 循环链表上（队尾入队、队首出队）
 *  - 时钟节拍由 RR_proc_tick 消耗 time_slice，耗尽时置 need_resched
 *  - 框架的 schedule()/wakeup_proc() 只调用本模块接口，不感知 RR 细节
 */

/*
 * RR_init - 初始化空的 RR 运行队列
 * 测试注入会在 memset 后直接调用 init，因此这里必须自行设置 max_time_slice。
 */
static void
RR_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));          // 空循环链表
    rq->proc_num = 0;                    // 尚无任何可运行进程
    rq->max_time_slice = MAX_TIME_SLICE; // 与 sched.h 中默认时间片一致
}

/*
 * RR_enqueue - 把可运行进程插入队尾，并保证时间片合法
 * list_add_before(头, 节点) 等价于插入到循环链表尾部。
 */
static void
RR_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(list_empty(&(proc->run_link)));
    list_add_before(&(rq->run_list), &(proc->run_link));

    // 时间片无效（已耗尽或过大）时，按队列上限重新赋予
    if (proc->time_slice == 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->proc_num++;
}

/*
 * RR_dequeue - 从运行队列移除指定进程，并保持 run_link/proc_num 一致
 */
static void
RR_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq);
    list_del_init(&(proc->run_link));
    rq->proc_num--;
}

/*
 * RR_pick_next - 返回队首进程；空队列返回 NULL
 * 本函数只“选出”，真正出队由框架随后调用 dequeue。
 */
static struct proc_struct *
RR_pick_next(struct run_queue *rq)
{
    list_entry_t *le = list_next(&(rq->run_list));
    if (le != &(rq->run_list))
    {
        return le2proc(le, run_link);
    }
    return NULL;
}

/*
 * RR_proc_tick - 每个时钟节拍消耗当前进程的时间片
 * 时间片耗尽后置 need_resched，由 trap 返回路径触发 schedule()。
 */
static void
RR_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}

/*
 * default_sched_class - RR 与通用调度框架的连接点
 * sched_init() 默认把 sched_class 指向这里。
 */
struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init,
    .enqueue = RR_enqueue,
    .dequeue = RR_dequeue,
    .pick_next = RR_pick_next,
    .proc_tick = RR_proc_tick,
};
/* ==================== 改代码结束 ==================== */
