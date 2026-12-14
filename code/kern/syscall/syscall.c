#include <unistd.h>
#include <proc.h>
#include <syscall.h>
#include <trap.h>
#include <stdio.h>
#include <pmm.h>
#include <assert.h>
#include <clock.h>
#include <error.h>

//lab5 请补充你在lab5中的代码
/* ==================== 开始改代码 ==================== */
/*
 * 各 sys_* 函数：把统一的参数数组 arg[]（依次来自 a1~a5）翻译成具体的内核语义，
 * 真正的进程管理/地址空间工作交给 proc.c 中的 do_* 接口完成。
 * 返回值会被 syscall() 写回 trapframe 的 a0，即用户态看到的返回值。
 * 这些函数必须定义在下方 syscalls[] 分发表之前，表中才能引用它们。
 */

/* SYS_exit：arg[0] = 退出码，进程退出（不会返回） */
static int
sys_exit(uint64_t arg[])
{
    int error_code = (int)arg[0];
    return do_exit(error_code);
}

/* SYS_fork：复制当前进程。子进程使用父进程当前的用户栈指针和 trapframe */
static int
sys_fork(uint64_t arg[])
{
    struct trapframe *tf = current->tf;
    uintptr_t stack = tf->gpr.sp;
    return do_fork(0, stack, tf);
}

/* SYS_wait：arg[0] = 等待的 pid（0 表示任意子进程），arg[1] = 存放退出码的用户地址 */
static int
sys_wait(uint64_t arg[])
{
    int pid = (int)arg[0];
    int *store = (int *)arg[1];
    return do_wait(pid, store);
}

/* SYS_exec：arg[0]=程序名，arg[1]=名字长度，arg[2]=ELF 镜像地址，arg[3]=镜像大小 */
static int
sys_exec(uint64_t arg[])
{
    const char *name = (const char *)arg[0];
    size_t len = (size_t)arg[1];
    unsigned char *binary = (unsigned char *)arg[2];
    size_t size = (size_t)arg[3];
    return do_execve(name, len, binary, size);
}

/* SYS_yield：主动让出 CPU */
static int
sys_yield(uint64_t arg[])
{
    return do_yield();
}

/* SYS_kill：arg[0] = 目标 pid */
static int
sys_kill(uint64_t arg[])
{
    int pid = (int)arg[0];
    return do_kill(pid);
}

/* SYS_getpid：返回当前进程 pid */
static int
sys_getpid(uint64_t arg[])
{
    return current->pid;
}

/* SYS_putc：arg[0] = 要输出到控制台的字符 */
static int
sys_putc(uint64_t arg[])
{
    int c = (int)arg[0];
    cputchar(c);
    return 0;
}

/* SYS_pgdir：打印当前进程正在使用的页表 */
static int
sys_pgdir(uint64_t arg[])
{
    print_pgdir();
    return 0;
}
/* ==================== 改代码结束 ==================== */



static int sys_gettime(uint64_t arg[]){
    return (int)ticks*10;
}
static int sys_lab6_set_priority(uint64_t arg[]){
    uint64_t priority = (uint64_t)arg[0];
    lab6_set_priority(priority);
    return 0;
}
// lab6 challenge1：按 pid 设置优先级/作业长度
static int sys_lab6_set_priority_by_pid(uint64_t arg[]){
    int pid = (int)arg[0];
    uint64_t priority = (uint64_t)arg[1];
    lab6_set_priority_by_pid(pid, priority);
    return 0;
}
// lab7：睡眠指定时间（基于 do_sleep 定时器）
static int sys_sleep(uint64_t arg[]){
    unsigned int time = (unsigned int)arg[0];
    return do_sleep(time);
}
static int (*syscalls[])(uint64_t arg[]) = {
    [SYS_exit]              sys_exit,
    [SYS_fork]              sys_fork,
    [SYS_wait]              sys_wait,
    [SYS_exec]              sys_exec,
    [SYS_yield]             sys_yield,
    [SYS_kill]              sys_kill,
    [SYS_getpid]            sys_getpid,
    [SYS_putc]              sys_putc,
    [SYS_pgdir]             sys_pgdir,
    [SYS_gettime]           sys_gettime,
    [SYS_lab6_set_priority]  sys_lab6_set_priority,
    [SYS_lab6_set_priority_by_pid] sys_lab6_set_priority_by_pid,
    [SYS_sleep]             sys_sleep,
};

#define NUM_SYSCALLS        ((sizeof(syscalls)) / (sizeof(syscalls[0])))

//lab5 function1 2413157
/* ==================== 开始改代码 ==================== */
/*
 * syscall - 系统调用总分发入口（由 exception_handler 调用）
 *  1. 从 current->tf 取出系统调用号 a0 和最多 5 个参数 a1~a5；
 *  2. 边界检查：编号必须落在分发表范围内且表项非空；
 *  3. 调用对应 sys_* 并把返回值写回 tf->gpr.a0；
 *  4. 非法编号：不 panic，而是返回 -E_INVAL，让用户程序自行处理
 *     （test_lab5_syscall 会检查编号 0 的返回值为 -E_INVAL）。
 */
void
syscall(void)
{
    struct trapframe *tf = current->tf;
    uint64_t arg[5];
    int num = tf->gpr.a0;
    if (num >= 0 && num < NUM_SYSCALLS && syscalls[num] != NULL)
    {
        arg[0] = tf->gpr.a1;
        arg[1] = tf->gpr.a2;
        arg[2] = tf->gpr.a3;
        arg[3] = tf->gpr.a4;
        arg[4] = tf->gpr.a5;
        tf->gpr.a0 = syscalls[num](arg);
        return;
    }
    cprintf("undefined syscall %d, pid = %d, name = %s.\n",
            num, current->pid, current->name);
    tf->gpr.a0 = -E_INVAL;
}
/* ==================== 改代码结束 ==================== */



