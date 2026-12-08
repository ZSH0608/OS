---
noteId: "075470a0f21711f18b7f1f6021a383fa"
tags: []

---

# Copy-on-Write（COW）Challenge 实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 5: 用户程序 —— Challenge: Copy-on-Write（写时复制） |
| **负责人** | 2411514-蒲富坤 |
| **小组成员** | 2413157-张书晗、2412888-刚栋冰、2411514-蒲富坤 |
| **完成日期** | 2026-12-02 |

---

## 一、挑战要求回顾

1. 实现 COW 写时复制：fork 时父子共享物理页并置为只读，任一方首次写入时通过缺页异常复制页面，保证两个进程的修改互不可见。
2. 提供实现代码、测试用例、设计报告（含 COW 各状态转换，类似有限状态自动机）。
3. 参考 <https://dirtycow.ninja/> 分析能否在 ucore 的 COW 实现中模拟 Dirty COW 错误及解决方案。
4. 说明用户程序是何时被预先加载到内存中的，与常用操作系统的加载有何区别、原因是什么。

---

## 二、COW 设计

经典 lab5 的 `copy_range` 在 fork 时是「整页 memcpy」的**立即复制**。COW 把它改成**惰性复制**：fork 时父子共享同一物理页、双方页表项都去掉写权限并打上一个软件标记位，谁先写谁再复制。

本实验基于已有的 `Page.ref` 引用计数、`page_insert/page_remove` 和 `PTE_SOFT` 软件位实现，共 5 处改动：

| 文件 | 改动 |
|------|------|
| `kern/mm/mmu.h` | 新增 `#define PTE_COW 0x100`（借用 `PTE_SOFT` 的 bit8 作 COW 标记） |
| `kern/mm/pmm.c` | `copy_range` 增加 `share` 分支：可写页去 `PTE_W` 加 `PTE_COW` 后父子共享同一物理页；只读页直接共享 |
| `kern/mm/vmm.c` | `dup_mmap` 把 `share` 改为 1；新增 `do_pgfault` 处理写缺页 |
| `kern/mm/vmm.h` | 声明 `do_pgfault(struct mm_struct*, uintptr_t, bool)` |
| `kern/trap/trap.c` | `exception_handler` 把三类 page fault 改走 `do_pgfault` |

核心思路：**只有「带 `PTE_COW` 标记的页 + 写缺页」才需要复制**，其余缺页（读只读页、写不可写页、未映射地址）一律按非法访问处理（lab5 尚无按需调页）。关键点：

- 父进程 PTE 必须**同步**去写、加 COW，否则父进程写不会触发缺页复制，父子仍会互相污染。
- 只读页（如代码段）直接共享、**不加** COW，否则用户对只读代码段的非法写会被误当成 COW 而放行。
- 缺页处理**不推进 sepc**，处理完由 trap 返回路径重新执行触发缺页的那条写指令。

---

## 三、COW 页的状态机（FSM）

以「一个物理页 + 它在各进程中的 PTE」为观察对象，可归纳出 4 个状态：

```
                 fork (copy_range, share)            写缺页 & ref==1
   ┌──────────┐  ───────────────────────────► ┌──────────────┐  ───────────┐
   │ S0 独占可写│                              │ S2 独占只读   │ ◄───────────┘
   │ ref==1   │ ◄──────────────────────────── │ ref==1      │  写缺页 & ref==1
   │  W, 无COW│   写缺页 & ref==1             │ 无W, 有COW  │   (原地去COW补W)
   └──────────┘                              └──────────────┘
        ▲                                          ▲
        │ 写缺页 & ref>1（写者得到新页 S0，         │ 其它共享者退出
        │            旧页 ref--）                  │ (ref 从 >1 降到 1)
        │                                          │
        │                ┌──────────────┐           │
        └────────────────┤ S1 共享只读   ├───────────┘
                         │ ref>=2       │
   (ref==0 → 物理页释放) │ 无W, 有COW(多方)│── fork ──► S1
                         └──────────────┘
```

转移表：

| 当前状态 | 触发事件 | 动作 | 下一状态 |
|----------|----------|------|----------|
| S0 独占可写 | fork（`copy_range` share） | 父子 PTE 去 `PTE_W` 加 `PTE_COW`，`page->ref` 1→2 | S1 共享只读 |
| S1 共享只读 | 写缺页且 `ref>1` | 分配新页复制内容，写者映射新页(可写)，旧页 `ref--` | 写者→S0；旧页→`ref==1`?S2:S1 |
| S1/S2 只读 | 写缺页且 `ref==1` | 原地清 `PTE_COW`、补回 `PTE_W` | S0 |
| S1/S2 只读 | 进程退出 `exit_mmap` | `page_remove_pte` 使 `ref--` | `ref==1`→S2；`ref==0`→释放 |

「`ref==1` 快路径」（S2→S0）对应：共享者都已退出、只剩当前进程时，写共享页**无需复制**，直接原地恢复可写即可——这是 COW 相比立即复制的主要性能收益之一。

---

## 四、实现代码（关键片段）

`kern/mm/pmm.c` 的 `copy_range` share 分支：

```c
if (share)
{
    // COW：父子共享同一物理页。可写页去写权限 + 打 COW 标记，
    // 只读页保持只读直接共享（不加 COW，避免写只读页被误当成 COW）。
    if (perm & PTE_W)
    {
        perm = (perm & ~PTE_W) | PTE_COW;
        *ptep = pte_create(page2ppn(page), PTE_V | perm); // 同步父 PTE
        tlb_invalidate(from, start);
    }
    if (page_insert(to, page, start, perm) != 0) // 子进程映射同一页，ref+1
        return -E_NO_MEM;
}
```

`kern/mm/vmm.c` 新增 `do_pgfault`：

```c
int do_pgfault(struct mm_struct *mm, uintptr_t addr, bool write)
{
    struct vma_struct *vma = find_vma(mm, addr);
    if (vma == NULL || vma->vm_start > addr)
        return -E_INVAL;

    pte_t *ptep = get_pte(mm->pgdir, addr, 0);
    if (ptep == NULL || !(*ptep & PTE_V))
        return -E_INVAL;

    if (write && (*ptep & PTE_COW))
    {
        pgfault_num++;
        struct Page *page = pte2page(*ptep);
        uint32_t perm = (*ptep & PTE_USER) | PTE_W;
        if (page_ref(page) > 1)
        {
            struct Page *npage = alloc_page();
            if (npage == NULL)
                return -E_NO_MEM;
            memcpy(page2kva(npage), page2kva(page), PGSIZE);
            if (page_insert(mm->pgdir, npage, addr, perm) != 0)
            {
                free_page(npage);
                return -E_NO_MEM;
            }
        }
        else
        {
            *ptep = pte_create(page2ppn(page), PTE_V | perm);
            tlb_invalidate(mm->pgdir, addr);
        }
        return 0;
    }
    return -E_INVAL;
}
```

`kern/trap/trap.c` 把 `CAUSE_FETCH/LOAD/STORE_PAGE_FAULT` 改走 `do_pgfault`（STORE 传 `write=1`，其余传 0），失败才 `fatal_fault`。

---

## 五、最终提示词（prompt）

与各功能模块同一风格，用于迭代生成该 COW 实现的提示词：

```markdown
[PROMPT]
**任务**：在 lab5 基础上实现 Copy-on-Write（COW）challenge。
修改 kern/mm/mmu.h、pmm.c、vmm.c、vmm.h、kern/trap/trap.c，
新增 user/cowtest.c 测试，并补一个读 COW 计数的系统调用。

**操作要求**：必须修改真实文件；只在现有 lab5 代码上增量修改；
不得破坏 do_fork/copy_mm/dup_mmap/copy_range 的非 COW 语义；
父子 PTE 权限与 Page.ref 引用计数必须严格同步。

[RELY]
Page{ref}、page_ref/page_ref_inc/page_ref_dec、page_insert（内部新页 ref+1、
旧映射 page_remove_pte 使旧页 ref-1）、page_remove、pte2page/page2ppn/page2kva、
pte_create、get_pte、tlb_invalidate；PTE_V/R/W/X/U、PTE_SOFT（0x300）；
mm_struct/vma_struct、find_vma；CAUSE_STORE/LOAD/FETCH_PAGE_FAULT、tf->tval。

[GUARANTEE]
#define PTE_COW 0x100
int copy_range(pde_t*, pde_t*, uintptr_t, uintptr_t, bool share);
int do_pgfault(struct mm_struct*, uintptr_t addr, bool write);
void exception_handler(struct trapframe*);

[SPECIFICATION]
## copy_range(share=true)
Pre: 父页有效。Post: 可写页父子双方 PTE 均去 PTE_W 加 PTE_COW 且共享同一物理页、
ref 对应映射数；只读页直接共享不加 COW；page_insert 失败返回 -E_NO_MEM。

## do_pgfault
Pre: 用户态页异常，addr=stval。Post: 仅「write 且 PTE_COW」处理：
ref>1 分配新页整页复制并 page_insert（写权限），旧页由 page_insert 减 ref；
ref==1 原地清 COW 补 PTE_W；其余一律返回 -E_INVAL；不推进 sepc。
```

---

## 六、测试用例与结果

新增用户程序 `user/cowtest.c`：全局可写变量 `cow_global`，fork 后子进程写它、父进程等待后校验自己的副本未被污染；再验证子进程退出后父进程写走 `ref==1` 快路径；最后用新增的 `SYS_getcow`（返回内核 `pgfault_num` 计数）断言 COW 确实**惰性**发生而非 fork 时全量复制。

```c
volatile int cow_global = 0xdeadbeef;
int main(void) {
    int before = getcow();
    int pid = fork();
    if (pid == 0) {            // 子进程写共享页
        cow_global = 0x11111111;
        exit(0);
    }
    waitpid(pid, NULL);
    assert(cow_global == 0xdeadbeef);   // 父进程副本未被污染
    cow_global = 0x22222222;            // ref==1 快路径
    assert(cow_global == 0x22222222);
    assert(getcow() > before);          // 证明 COW 真的被触发
    cprintf("cowtest pass.\n");
    return 0;
}
```

运行结果（`make build-cowtest && make qemu`，完整日志见 `images/cowtest.log`）：

```text
kernel_execve: pid = 2, name = "cowtest".
cowtest: before fork, cow = 0, cow_global = 0xdeadbeef
child: cow_global = 0x11111111
parent: cow_global = 0xdeadbeef (expect 0xdeadbeef)
parent: after exclusive write, cow_global = 0x22222222
cowtest: after, cow = 4 (before = 0)
cowtest pass.
all user-mode processes have quit.
init check memory pass.
```

三条结论都可从日志直接读出：隔离性（父进程仍为 `0xdeadbeef`）、`ref==1` 快路径（`0x22222222`）、惰性复制（COW 计数 0→4）。`init check memory pass.` 说明 COW 的引用计数与退出回收没有泄漏。

**回归验证**：COW 作用于所有 fork，因此重新跑 `make grade` 确认标准测试不回归，结果 **123/130**，与改造前完全一致（唯一 `divzero` 为本机 GCC16 优化导致，非本 challenge 引入）。`forktest`（连续 32 次 fork/wait）、`exit`、`spin`、`badarg` 均 OK，说明共享页在频繁复制、退出、杀死等场景下引用计数正确。

---

## 七、Dirty COW 参照分析

[Dirty COW](https://dirtycow.ninja/)（CVE-2016-5195）是 Linux 内核 COW 实现中的**竞态条件**漏洞：进程对只读文件映射的私有页发起写时，内核本应复制一份私有页再写；但 `get_user_pages`/`follow_page` 的「检查是否需 COW」与「真正映射写页」之间存在 **TOCTOU（检查-使用时间差）**窗口。另一个线程用 `madvise(MADV_DONTNEED)` 在该窗口内把 PTE 摘掉，写路径就绕过 COW、直接写进了共享的只读页，从而实现越权写任意只读文件（提权）。

**能否在 ucore lab5 中模拟？结论是：不能直接复现，但能提炼出可迁移的教训。**

1. lab5 缺少触发条件：没有文件映射 `mmap`、没有 `madvise`/`MADV_DONTNEED`、也没有 `/proc/self/mem` 这类写内存的旁路；用户态也未暴露 `SYS_clone`（`CLONE_VM` 路径在内核里存在但没有系统调用入口），因此不存在多线程共享同一 `mm` 的并发写。
2. lab5 的执行模型是单 CPU、非抢占的（仅时钟中断在 trap 返回前触发调度），`do_pgfault` 的一次页表遍历内没有并发打断点，天然规避了 TOCTOU。
3. **可迁移的教训**：我们的 `do_pgfault` 在「判断 `page_ref > 1` → 决定复制 → 分配新页」这段里读写了页表与引用计数，但**没有持 `mm->mm_lock`**。在单核单线程模型下安全，但一旦引入多核或共享 `mm` 的线程，就会复现 Dirty COW 同款问题——`ref` 判断与 `alloc_page/page_insert` 之间若被并发 `unmap` 或另一写者插入，可能出现 use-after-free 或写穿共享页。正确的加固方式是把这段决策放进 `mm_lock` 临界区（正如 `dup_mmap` 已经做的），这也正是 Dirty COW 之后 Linux 对 COW 路径加锁/复检的修复思路。

---

## 八、用户程序是何时被预先加载到内存的？

lab5 的用户程序采用 **Link-in-Kernel（链接进内核）** 方式，而不是从磁盘文件加载：

1. 编译时 `user/exit.c` 等被 `user.ld` 链接成 `obj/__user_exit.out`，再经 `objcopy` 转成二进制片段，以符号 `_binary_obj___user_exit_out_start/_size` 的形式**直接嵌入内核镜像**（见 `proc.c` 的 `KERNEL_EXECVE` 宏）。
2. 内核镜像 `ucore.img` 在启动时由 QEMU/OpenSBI 一次性装入内存，这些用户程序二进制随之就位。
3. 运行时 `user_main → kernel_execve → do_execve → load_icode` 的「装载」，本质是从**内存里的 ELF 片段**解析段、建页表、复制内容，而不是从磁盘读文件。

与常用 OS 的区别：Linux 等系统的 `execve` 是从磁盘文件系统（页面缓存）读取 ELF、按需建立映射（demand paging），代码段还可以跨进程共享同一份页缓存。而 lab5 此时**还没有文件系统和磁盘驱动**（那是 lab8 的内容），为了能跑第一个用户程序，最简做法就是把程序二进制编进内核镜像。这也顺带回答了「第一个用户程序哪来的」这个鸡生蛋问题：它不依赖任何运行期 I/O，内核一启动就能把它解析出来。

---

## 九、实现迭代过程

本 challenge 的实现经历了 2 次迭代：

**第一次迭代：** 按「去写 + COW 位 + 缺页复制」的朴素思路直接写，暴露两个问题：(1) 最初对所有共享页（含只读代码段）都打 `PTE_COW`，导致对只读代码页的非法写会被 `do_pgfault` 当成 COW 放行、反而分配可写页；(2) `do_pgfault` 用 `page_insert` 重映射后没有意识到它会自动回收旧映射并减引用计数，一度手动 `page_remove` 造成重复减计数。

**问题解决策略：** 针对 (1)，`copy_range` 只在 `perm & PTE_W` 时才去写打 COW，只读页直接共享；针对 (2)，梳理 `page_insert` 内部语义（新页 ref+1、旧映射 `page_remove_pte` 使旧页 ref-1），删除手动回收。

**最终结果：** 见上文测试日志，`cowtest pass.` 且 `make grade` 保持 123/130 不回归。关键改进点：① 只对可写页打 COW，避免把非法写误判为 COW；② `ref==1` 走原地快路径、`ref>1` 才真正复制；③ 依赖 `page_insert` 统一维护引用计数，避免手工增减出错。
