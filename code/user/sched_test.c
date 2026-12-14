#include <ulib.h>
#include <stdio.h>

/*
 * sched_test - lab6 challenge1 的调度算法对比测试程序
 *
 * 观察不同调度算法下「作业的开始顺序」：
 *   - 父进程 fork 出 N 个子进程，每个子进程有明确的「作业长度」job_len（值越小作业越短）；
 *   - 父进程在 fork 后立刻用 lab6_setpriority_by_pid 把子进程的作业长度写入
 *     lab6_priority（非抢占 SJF 必须在第一次调度前就知道各作业长度）；
 *   - 父进程随后退出，剩下 N 个子进程由调度器依次选出运行。
 *
 * 期望现象：
 *   - FIFO：子进程按 fork 顺序开始（job 0,1,2,3,4）；
 *   - SJF ：子进程按作业长度从小到大开始（len=1 的 job 2 先跑，即 2,4,1,3,0）。
 * 通过对比「start」输出的顺序即可区分两种算法。
 */

#define N 5

/* 作业长度故意与 fork 顺序错开：fork 顺序 0..4，长度 {5,3,1,4,2} */
int job_len[N] = {5, 3, 1, 4, 2};

static void
spin(int rounds)
{
    int i, k;
    volatile int j = 0;
    for (i = 0; i < rounds; i++)
    {
        for (k = 0; k < 1000000; k++)
        {
            j = j + 1; // 忙等，模拟 CPU burst，volatile 阻止被优化掉
        }
    }
}

int
main(void)
{
    int i;
    int pids[N];

    for (i = 0; i < N; i++)
    {
        if ((pids[i] = fork()) == 0)
        {
            /* 子进程：作业长度已由父进程设置，这里做与长度成正比的工作 */
            cprintf("job %d start (len=%d) at %d ms\n", i, job_len[i], gettime_msec());
            spin(job_len[i] * 5);
            cprintf("job %d done at %d ms\n", i, gettime_msec());
            exit(0);
        }
        if (pids[i] > 0)
        {
            /* 父进程在 fork 后、子进程被调度前设置其作业长度 */
            lab6_setpriority_by_pid(pids[i], job_len[i]);
        }
    }

    cprintf("parent forked all, exiting\n");
    exit(0);
}
