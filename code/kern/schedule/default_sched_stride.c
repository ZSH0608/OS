#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>
#include <stdio.h>

//lab6 function3 2412888
/* ==================== 开始改代码 ==================== */
/*
 * Stride Scheduling 调度模块（斜堆优先队列实现）
 *
 * 规则摘要：
 *  - 每次选出当前 stride 最小的可运行进程；
 *  - 被选中后 stride += BIG_STRIDE / priority（priority==0 时按 1 处理）；
 *  - 经过足够多时间片后，各进程获得的调度次数与优先级成正比；
 *  - stride 为 uint32_t，比较时用有符号差值，正确处理无符号溢出。
 *
 * BIG_STRIDE 取 2^31-1，保证任意两进程 stride 之差不超过该上界，
 * 从而 (int32_t)(a - b) 能反映理论大小关系。
 */
#define BIG_STRIDE 0x7FFFFFFF

/*
 * proc_stride_comp_f - 斜堆比较函数：stride 更小的进程优先
 * 参数 a/b 指向进程中的 lab6_run_pool 节点。
 * 用有符号 32 位差值比较，避免 uint32 溢出导致次序颠倒。
 */
static int
proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *p = le2proc(a, lab6_run_pool);
    struct proc_struct *q = le2proc(b, lab6_run_pool);
    int32_t c = (int32_t)(p->lab6_stride - q->lab6_stride);
    if (c < 0)
    {
        return -1;
    }
    else if (c > 0)
    {
        return 1;
    }
    return 0;
}

/*
 * stride_init - 初始化空的 Stride 运行队列
 */
static void
stride_init(struct run_queue *rq)
{
    list_init(&(rq->run_list)); // 兼容字段：保持为空链表
    rq->lab6_run_pool = NULL;   // 斜堆为空
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

/*
 * stride_enqueue - 把进程插入斜堆，并纠正非法时间片
 */
static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    rq->lab6_run_pool =
        skew_heap_insert(rq->lab6_run_pool, &(proc->lab6_run_pool), proc_stride_comp_f);

    if (proc->time_slice == 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->proc_num++;
}

/*
 * stride_dequeue - 从斜堆移除进程，同步 proc_num / 队头指针
 */
static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    rq->lab6_run_pool =
        skew_heap_remove(rq->lab6_run_pool, &(proc->lab6_run_pool), proc_stride_comp_f);
    rq->proc_num--;
}

/*
 * stride_pick_next - 返回当前 stride 最小的进程，并累加其步长
 * 本函数不负责出队；出队由框架随后调用 dequeue。
 */
static struct proc_struct *
stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL)
    {
        return NULL;
    }

    struct proc_struct *p = le2proc(rq->lab6_run_pool, lab6_run_pool);

    // priority==0 时按 1 处理，避免除零，并与 lab6_set_priority 的约定一致
    if (p->lab6_priority == 0)
    {
        p->lab6_stride += BIG_STRIDE;
    }
    else
    {
        p->lab6_stride += BIG_STRIDE / p->lab6_priority;
    }
    return p;
}

/*
 * stride_proc_tick - 与 RR （RR_proc_tick）相同的时间片消耗语义
RR 和 Stride 的节拍处理代码
 */
static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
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
 * stride_sched_class - Stride 与通用调度框架的连接点
 * 切换方式：在 sched_init() 中把 sched_class 指向本对象。
 */
struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
/* ==================== 改代码结束 ==================== */
