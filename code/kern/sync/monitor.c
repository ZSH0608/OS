#include <stdio.h>
#include <monitor.h>
#include <kmalloc.h>
#include <assert.h>


// Initialize monitor.
void     
monitor_init (monitor_t * mtp, size_t num_cv) {
    int i;
    assert(num_cv>0);
    mtp->next_count = 0;
    mtp->cv = NULL;
    sem_init(&(mtp->mutex), 1); //unlocked
    sem_init(&(mtp->next), 0);
    mtp->cv =(condvar_t *) kmalloc(sizeof(condvar_t)*num_cv);
    assert(mtp->cv!=NULL);
    for(i=0; i<num_cv; i++){
        mtp->cv[i].count=0;
        sem_init(&(mtp->cv[i].sem),0);
        mtp->cv[i].owner=mtp;
    }
}

// Free monitor.
void
monitor_free (monitor_t * mtp, size_t num_cv) {
    kfree(mtp->cv);
}

//lab7 function1 2411514
/* ==================== 开始改代码 ==================== */
/*
 * cond_wait / cond_signal —— 基于 Hoare 管程（signal-and-wait）语义的条件变量。
 *
 * 关键不变量：调用这两个函数时，当前进程一定已经持有管程的 mutex
 * （即已经在 down(&mtp->mutex) 之后、up(&mtp->mutex) 之前的临界区内）。
 *
 * 管程用 next 信号量 + next_count 实现「信号者让位」：
 *   - cond_signal 唤醒一个等待者后，信号者自己 down(next) 睡眠，
 *     把管程执行权先交给被唤醒者（这就是 signal-and-wait）；
 *   - 被唤醒者离开管程时，若 next_count>0 则 up(next) 把执行权交回信号者，
 *     否则 up(mutex) 释放管程。
 */

/* 唤醒一个等待在条件变量上的进程；若无人等待则什么也不做（signal 丢失）。
 * 有等待者时：next_count++ 记录「将有一个信号者挂起」，up(cv->sem) 唤醒等待者，
 * 然后 down(next) 让自己睡眠，等被唤醒者交回执行权后再 next_count--。
 */
void
cond_signal(condvar_t *cvp)
{
    if (cvp->count > 0)
    {
        cvp->owner->next_count++;
        up(&(cvp->sem));             // 唤醒一个等待者
        down(&(cvp->owner->next));   // 信号者让位，睡眠等待接回管程
        cvp->owner->next_count--;
    }
}

/* 当前进程暂时不能继续，等待条件变量：cvp->count++ 登记等待，
 * 释放管程（有信号者挂起则 up(next) 交回给信号者，否则 up(mutex) 释放），
 * 然后 down(cv->sem) 睡眠；被 cond_signal 唤醒后 count-- 返回，
 * 此时按 Hoare 语义当前进程已重新持有管程。
 */
void
cond_wait(condvar_t *cvp)
{
    cvp->count++;
    if (cvp->owner->next_count > 0)
    {
        up(&(cvp->owner->next));     // 有信号者在等，把管程交回给它
    }
    else
    {
        up(&(cvp->owner->mutex));    // 否则释放管程互斥锁
    }
    down(&(cvp->sem));               // 在条件变量上睡眠
    cvp->count--;                    // 被唤醒，等待者数减一
}
/* ==================== 改代码结束 ==================== */
