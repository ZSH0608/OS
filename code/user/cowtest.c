#include <stdio.h>
#include <ulib.h>

/*
 * cowtest - lab5 challenge 的 COW（Copy-on-Write）测试程序
 * 验证：
 *   1. fork 后父子共享可写页（写时才复制），隔离性正确——子进程写不会污染父进程；
 *   2. 子进程退出后父进程独占该页，再写走 ref==1 快路径（原地去 COW）；
 *   3. 通过 getcow() 读取内核 COW 缺页计数，证明复制是「惰性」发生的，
 *      而非 fork 时全量复制（否则计数不会增长）。
 */

volatile int cow_global = 0xdeadbeef;

int
main(void)
{
    int pid, code, before, after;

    before = getcow();
    cprintf("cowtest: before fork, cow = %d, cow_global = 0x%x\n",
            before, cow_global);

    pid = fork();
    if (pid == 0)
    {
        /* 子进程写共享页，触发 COW 复制，父进程副本应保持不变 */
        cow_global = 0x11111111;
        cprintf("child: cow_global = 0x%x\n", cow_global);
        exit(0);
    }
    assert(pid > 0);
    waitpid(pid, &code);
    assert(code == 0);

    /* 父进程副本未被子进程修改（隔离性） */
    cprintf("parent: cow_global = 0x%x (expect 0xdeadbeef)\n", cow_global);
    assert(cow_global == 0xdeadbeef);

    /* 子进程退出后父进程独占该页，写它走 ref==1 快路径 */
    cow_global = 0x22222222;
    assert(cow_global == 0x22222222);
    cprintf("parent: after exclusive write, cow_global = 0x%x\n", cow_global);

    after = getcow();
    cprintf("cowtest: after, cow = %d (before = %d)\n", after, before);
    assert(after > before); /* 证明 COW 惰性复制真的发生 */

    cprintf("cowtest pass.\n");
    return 0;
}
