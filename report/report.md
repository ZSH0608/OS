---
noteId: "f596aa70f7d611f19c941b29bc9fb9c3"
tags: []

---

# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 7: 同步互斥 |
| **小组成员** | 2413157-张书晗、2411514-蒲富坤、2412888-刚栋冰 |
| **完成日期** | 2026-12-14 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2411514-蒲富坤 | 功能模块一（条件变量）、功能模块二（基于管程的哲学家就餐）及实验报告 |
| 2412888-刚栋冰 | 功能模块三（内核同步基础设施理解题）、Challenge 1（死锁和重入探测）、Challenge 2（简化的 RCU 机制） |
| 2413157-张书晗 | |

---

## 一、实验目的

1. 理解操作系统的同步互斥设计实现；
2. 理解底层支撑技术：禁用中断、定时器、等待队列；
3. 理解 ucore 中信号量（semaphore）机制的具体实现；
4. 理解管程（monitor）机制，在 ucore 内核中增加基于管程的条件变量（condition variable）支持；
5. 了解经典进程同步问题（哲学家就餐问题），并能用同步机制解决。
6. 通过锁的持有关系和等待关系检测循环等待，识别递归加锁与临界区重叠。
7. 实现简化的 RCU，验证新版本发布后旧版本可以安全回收的条件。

---

## 二、实验环境

- 工具链：riscv64-unknown-elf-gcc 14.2.0、qemu-system-riscv64 10.2.1（WSL Ubuntu）
- AI 工具：Claude Code（终端 Agent），底层模型 DeepSeek-V4

---

## 三、实验整体逻辑分析

本实验围绕「同步原语 → 条件变量与管程 → 经典同步问题」三条主线展开，目标是让内核从「已具备进程调度、睡眠唤醒、信号量」进一步走到「能用管程和条件变量组织复杂的线程协作」。执行关系链为：

**哲学家线程 → 管程 → 条件变量 → 信号量 → 等待队列 → 进程睡眠与唤醒 → 进程调度**

其中底层的等待队列（`wait.c`）、信号量（`sem.c`）和调度机制由实验框架提供，学生主要完成条件变量（`cond_wait`/`cond_signal`）和基于管程的哲学家就餐（`phi_*_condvar`）。

在进入 lab7 功能模块前，本实验需要先回填 lab2~lab6 代码（物理/虚拟内存、trap、进程、调度），并新增 lab7 的定时器基础设施（`timer_t`/`add_timer`/`run_timer_list`）与 `do_sleep`，因为哲学家就餐里的「思考/进餐一段时间」依赖定时器睡眠。

---

## 四、实验内容与实现

### 功能模块一：条件变量功能

**负责人：** 2411514-蒲富坤

#### 模块功能描述

**需要实现/修改的函数：**

```c
void cond_wait(condvar_t *cvp);    // kern/sync/monitor.c
void cond_signal(condvar_t *cvp);  // kern/sync/monitor.c
```

**功能说明：**

- 作用：在已实现的管程和内核信号量基础上提供条件变量同步机制，使多个内核线程能围绕某个共享条件进行等待和通知。
- 采用的语义是 **Hoare 管程（signal-and-wait）**：`cond_signal` 唤醒一个等待者后，信号者自己 `down(next)` 睡眠，把管程执行权先交给被唤醒者；被唤醒者离开管程时若 `next_count>0` 则 `up(next)` 交回给信号者。
- 关键不变量：调用这两个函数时，当前进程一定已持有管程的 `mutex`。
- 与其它模块关系：依赖框架提供的信号量（`up`/`down`）、等待队列和进程调度；是后续用管程实现哲学家就餐的基础。

**关键数据结构：**

```c
typedef struct condvar{
    semaphore_t sem;   // 用于阻塞/唤醒等待该条件变量的线程
    int count;         // 正在等待的线程数
    monitor_t * owner; // 所属管程
} condvar_t;

typedef struct monitor{
    semaphore_t mutex; // 保证管程互斥访问
    semaphore_t next;  // 挂起 signal 者
    int next_count;    // 挂在 next 上的信号者数
    condvar_t *cv;     // 条件变量数组
} monitor_t;
```

#### 实现代码

```c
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

void
cond_wait(condvar_t *cvp)
{
    cvp->count++;
    if (cvp->owner->next_count > 0)
        up(&(cvp->owner->next));     // 有信号者在等，把管程交回给它
    else
        up(&(cvp->owner->mutex));    // 否则释放管程互斥锁
    down(&(cvp->sem));               // 在条件变量上睡眠
    cvp->count--;                    // 被唤醒，等待者数减一
}
```

#### 实现迭代过程

本模块实现经历 1 次主要修正：初版把「离开管程」统一写成 `up(&mtp->mutex)`，没有区分「是否有信号者挂在 next 上」。当 `cond_signal` 之后信号者让位挂起（`next_count>0`）时，被唤醒者离开管程应该 `up(next)` 交回给信号者，而不是 `up(mutex)`（否则 mutex 会被重复释放、信号者永久睡眠）。修正后按 Hoare 管程的 `next`/`next_count` 协议处理交接。

---

### 功能模块二：基于管程的哲学家就餐功能

**负责人：** 2411514-蒲富坤

#### 模块功能描述

**需要实现/修改的函数：**

```c
static void phi_test_condvar(int i);        // kern/sync/check_sync.c
static void phi_take_forks_condvar(int i);  // kern/sync/check_sync.c
static void phi_put_forks_condvar(int i);   // kern/sync/check_sync.c
```

**功能说明：**

- 作用：使用模块一提供的管程 + 条件变量解决经典的哲学家就餐问题（5 个哲学家、5 根筷子，避免死锁）。
- 状态机：每个哲学家 `state_condvar[i] ∈ {THINKING, HUNGRY, EATING}`，只有左右邻居都不在 `EATING` 时，`HUNGRY` 的哲学家才能转为 `EATING`。
- `phi_test_condvar(i)`：判断 i 是否具备进餐条件，满足则置 `EATING` 并 `cond_signal` 通知它。
- `phi_take_forks_condvar(i)`：进管程、置 `HUNGRY`、`phi_test`；不满足则 `cond_wait` 等待。
- `phi_put_forks_condvar(i)`：进管程、置 `THINKING`、`phi_test` 左右邻居，唤醒可能已满足条件的邻居。
- 与信号量版（`phi_*_sema`）的区别：互斥交给管程 `mutex`，「等待/通知某哲学家可进餐」交给条件变量 `cv[i]`，而不是每个哲学家一个信号量。

#### 实现代码

```c
void
phi_test_condvar(int i)
{
    if (state_condvar[i] == HUNGRY &&
        state_condvar[LEFT] != EATING &&
        state_condvar[RIGHT] != EATING)
    {
        state_condvar[i] = EATING;
        cond_signal(&mtp->cv[i]);
    }
}

void
phi_take_forks_condvar(int i)
{
    down(&(mtp->mutex));
    state_condvar[i] = HUNGRY;
    phi_test_condvar(i);
    if (state_condvar[i] != EATING)
        cond_wait(&mtp->cv[i]);
    if (mtp->next_count > 0)
        up(&(mtp->next));
    else
        up(&(mtp->mutex));
}

void
phi_put_forks_condvar(int i)
{
    down(&(mtp->mutex));
    state_condvar[i] = THINKING;
    phi_test_condvar(LEFT);
    phi_test_condvar(RIGHT);
    if (mtp->next_count > 0)
        up(&(mtp->next));
    else
        up(&(mtp->mutex));
}
```

#### 实现迭代过程

本模块实现经历 1 次主要修正：初版 `phi_take_forks_condvar` 的「离开管程」直接 `up(&mtp->mutex)`，忽略了 `cond_wait` 被唤醒后「信号者还挂在 next 上」的情况，导致哲学家在嵌套信号场景下 mutex 释放/抢占错乱。修正为统一的离开协议：`next_count>0` 时 `up(next)`，否则 `up(mutex)`。

---

### 功能模块三：内核同步基础设施（理解题）

**负责人：** 2412888-刚栋冰

本题沿用 [sem.c](../code/kern/sync/sem.c)、[wait.c](../code/kern/sync/wait.c) 和 [sched.c](../code/kern/schedule/sched.c) 的实现。假设 `sem_init(&sem, 0)` 后 A 最先申请资源，B 稍后提供一份资源。

#### 1. 信号量记录什么？

`semaphore_t` 把可用份数 `value` 和对应的等待队列 `wait_queue` 放在一起。`sem_init` 写入初值并调用 `wait_queue_init` 建立空链表。初值为 0 时没有可用资源，队列也可以为空。本实现只在计数大于零时扣减，等待人数要从队列判断。

#### 2. 等待队列如何组织线程？

`wait_queue_t` 只包含链表头。A 在自己的内核栈上创建 `wait_t`，其中 `proc` 指向 A 的进程控制块，`wait_link` 用于挂链，`wakeup_flags` 记录被唤醒的原因。睡眠原因 `wait_state` 保存在进程控制块中。新节点插到队尾，释放资源时先取队首，所以最早等待的人先得到许可。调度器的运行队列则保存有资格竞争 CPU 的线程。

#### 3. 为什么 down 会阻塞？

`down` 调用 `__down(sem, WT_KSEM)`。在单核环境下，内核关中断保护检查计数和登记等待的全过程，避免 B 恰好在检查与入队之间发出通知。若有资源，A 扣减计数，恢复中断状态并返回。此时计数为 0，A 调用 `wait_current_set(&sem.wait_queue, wait, WT_KSEM)`，把自己置为 `PROC_SLEEPING`，记录等待原因并入队。恢复中断状态后，A 执行 `schedule()`。调度器只把仍为 `PROC_RUNNABLE` 的当前线程放回运行队列，A 因而让出 CPU。

若 A 使用 `try_down(&sem)`，有资源时同样扣减并返回真，资源不足时直接返回假，不入队，也不主动调度。

#### 4. 为什么 up 能唤醒 A？

B 在 `__up` 中关中断并查找队首。若无人等待，就执行 `value++`，保留这份许可。若队首是 A，B 校验其等待原因后调用 `wakeup_wait(&sem.wait_queue, wait, WT_KSEM, 1)`。最后的参数表示将节点摘链。随后写入唤醒标志，并通过 `wakeup_proc` 清除 A 的 `wait_state`，将 A 改为 `PROC_RUNNABLE` 并放入运行队列。

题面给出的是简化接口。此分支的 `wakeup_first(queue, flags, del)` 封装了取队首和调用 `wakeup_wait` 两步。`__up` 展开这两步，以便区分空队列并检查等待原因。**有等待者时，B 把许可直接交给 A，计数仍为 0。** 即使第三个线程比 A 更早运行，也不能再领取这份许可。

#### 5. A 在哪里恢复执行？

`wakeup_proc` 没有切换上下文。B 可以继续执行，直到发生下一次调度。调度器通过 `sched_class_pick_next` 选出线程，轮到 A 时由 `proc_run` 恢复其上下文。A 从 `__down` 中的 `schedule()` 调用之后继续，执行 `wait_current_del` 做条件清理。正常唤醒已经摘链，因此不会重复删除。A 核对 `wakeup_flags == WT_KSEM` 后成功返回，无需再次扣减计数。

| 事件 | 可用份数 | 信号量等待队列 | A 的状态及位置 |
|---|---:|---|---|
| 初始化 | 0 | 空 | A 正在执行 |
| A 执行 `down` 并让出 CPU | 0 | A | `PROC_SLEEPING` |
| B 执行 `up` | 0 | 空 | `PROC_RUNNABLE`，等待调度 |
| 调度器选中 A | 0 | 空 | `PROC_RUNNABLE`，`current == A`，从 `down` 返回 |

### 扩展练习 Challenge 1　在 ucore 中实现简化的死锁和重入探测机制

**负责人：** 2412888-刚栋冰

#### 设计与实现

实现见 [sync_check.c](../code/kern/sync/sync_check.c) 和 [sync_check.h](../code/kern/sync/sync_check.h)。在信号量版哲学家中，拿叉子和放叉子两个操作共享同一把受检互斥锁、同一个 `state_sema` 临界区标记。每人的通知信号量 `s[i]` 仍允许其他线程发出通知。

**等待关系。** 每把 `checked_mutex_t` 内含一个初值为 1 的信号量并记录唯一持有者 `owner`。每个线程的 `waiting_on` 指向当前申请的锁。互斥和不可抢占由独占、仅持有者可解锁的规则保证。线程持有一把锁又请求另一把被占用的锁时出现持有并等待。此时 `checked_lock` 在阻塞前沿着“线程 → 等待的锁 → 持有者”遍历。遇到没有等待其他受检锁的持有者就允许阻塞，回到申请者则四个必要条件同时成立，打印各条边并停在监视器。对同一把锁的递归申请单独报告。一次检查的开销与等待链长度成正比。

**交接与重入。** 在单核上用关中断保护依赖关系更新。释放锁时，从信号量队首取得下一位持有者，清除其等待边，再调用 `up`。这样即使被唤醒者尚未运行，锁也已有正确的归属。临界区入口 `cs_enter` 和出口 `cs_leave` 独立记录当前在区内的线程。若入口已有记录，同一 PID 表示递归进入，不同 PID 表示两个线程的临界区执行区间重叠。即使第二个线程漏掉加锁，只要保留入口标记也能检测。退出线程时断言其持有记录和 RCU 嵌套深度均已清零。

**诊断范围。** 本分支的 `panic` 会先调用 `sbi_shutdown`，因此探测器直接进入 `kmonitor(NULL)`。控制台将 SBI 暂无输入的返回值 −1 转成轮询所需的 0，防止反复打印提示符。检测仅覆盖使用这些接口的独占锁和已标记临界区。普通计数信号量、管程条件通知、I/O 等依赖不进入等待图。发现环后停机供检查，不自动解除死锁。

#### 实测等待链与诊断结果

正常竞争和死锁测试的初始状态相同。PID 1 持有 A，PID 12 持有 B 并等待 A。如果 PID 1 释放 A，PID 12 就能继续运行。如果 PID 1 转而申请 B，探测器在它入队前打印以下信息。

```text
[sync] deadlock: circular wait
  pid=1 waits for B held by pid=12
  pid=12 waits for A held by pid=1
Welcome to the kernel debug monitor!!
```

两条等待边首尾相接。若允许 PID 1 睡眠，两个线程都无法执行解锁操作。另两组独立测试分别输出 `recursive lock: A, pid=1, owner=1` 和 `critical section overlap: shared, pid=12, owner=1`。前者指出同一线程重复申请锁，后者指出两个不同线程同时处于同一临界区。三组异常测试均在 `K>` 下成功执行了 `help`。

### 扩展练习 Challenge 2　在 ucore 中实现简化的 RCU 机制

**负责人：** 2412888-刚栋冰

#### 设计与实现

实现见 [rcu.c](../code/kern/sync/rcu.c) 和 [rcu.h](../code/kern/sync/rcu.h)。参考 [Linux 内核 RCU 文档](https://docs.kernel.org/RCU/whatisRCU.html)，将发布新对象和回收旧对象分开。写者可以在读者使用旧对象时发布新版本，只有释放旧对象需要等待宽限期。

1. **登记读者。** `proc_init` 初始化全局 RCU 状态。`rcu_read_lock` 在最外层进入时保存当前代号 `epoch` 并增加对应的 `readers[epoch]`。嵌套进入只增加当前线程的 `rcu_depth`。计数和代号更新期间短暂关中断，读数据期间可以调度。
2. **复制和发布。** 写者复制旧对象，在副本上完成修改，再用 `rcu_assign_pointer` 以 release 语义发布。读者用 `rcu_dereference` 以 acquire 语义读取指针。同一段逻辑若需要一致快照，应保存一次取得的指针。即使仍在读临界区，再次读取全局指针也可能看到新版。
3. **等待旧读者。** `synchronize_rcu` 用 `grace_period` 串行化宽限期，避免两次翻转复用仍在使用的计数器。写者切换代号，后续新读者登记在另一组。旧计数为零时直接返回，否则在 `drained` 上睡眠。最后一个旧读者在最外层 `rcu_read_unlock` 中发出通知。即使通知先于写者睡眠，信号量也会保留它。
4. **回收。** 宽限期结束后，写者才能 `kfree(old)`。新的读者仍可持有新版引用。读者退出最外层后不能继续解引用旧指针，也不能在读临界区内等待自身的宽限期。

本实现仅面向单核、线程上下文。为便于在 ucore 中构造交错执行，允许读者在区内睡眠，这一点与常规 Linux RCU 的读侧约束不同。写者更新同一对象时须另行互斥，本实验使用单写者。暂不支持多核计数同步或异步 `call_rcu` 回调。

#### 宽限期与回收时机

下表跟踪一次更新中参与计数的线程数。父线程嵌套进入读区时沿用最外层登记的代号，因此不会重复计数。

| 事件 | 旧代读者数 | 新代读者数 | 写者能否回收 v1 |
|---|---:|---:|---|
| 父线程和另一位读者保存 v1，写者发布 v2 并切换代号 | 2 | 0 | 否 |
| 新读者取得 v2，父线程嵌套进入读区 | 2 | 1 | 否 |
| 另一位旧读者退出，父线程退出内层读区 | 1 | 1 | 否，父线程仍持有 v1 |
| 父线程退出最外层读区 | 0 | 1 | 可以，最后一个旧读者唤醒写者 |

串口日志记录了对应的执行顺序。

```text
[rcu] new reader sees v2
[rcu] old reader still sees v1, writer blocked
[rcu] reclaimed v1
[rcu] nested reads, grace period and cleanup PASS
```

测试让新读者拿到 v2 后留在读区内，直到收到 v1 已回收的通知。测试能结束，说明本轮宽限期无需等待新读者退出。旧读者退出前对 v1 的值和写者睡眠状态的断言也均通过。

---

## 五、测试与验证

### 两个 Challenge 的复现与结果

本次验证使用 WSL 2 Ubuntu、RISC-V GCC 10.2.0 和 QEMU 10.2.1，默认单核、Stride 调度。在已配置交叉编译器的 WSL 终端中执行以下命令。

```bash
cd /mnt/d/OS/lab7/code
python3 tools/check_challenges.py
make grade
```

[自动测试脚本](../code/tools/check_challenges.py) 在临时副本中分别构建四个镜像，检查串口输出顺序。三个异常用例还会向监视器发送 `help` 并检查回复。内核测试见 [check_challenges.c](../code/kern/sync/check_challenges.c)，本次实测输出见 [qemu_challenges.log](images/qemu_challenges.log)。

| 构建选项 | 测试过程与判据 | 结果 |
|---|---|---|
| 默认 | 子线程持 B 等 A，父线程释放 A。子线程应获得 A、退出临界区并释放两锁，随后完成 RCU 测试 | PASS |
| `-DTEST_DEADLOCK` | 父线程持 A 再申请 B，子线程持 B 等 A。打印 PID 1 → B → PID 12 → A → PID 1，并进入监视器 | PASS |
| `-DTEST_RECURSION` | 持有 A 的线程再次申请 A，报告 `recursive lock` 并进入监视器 | PASS |
| `-DTEST_CS_OVERLAP` | 父线程仍在 shared 内，子线程绕过锁进入同一区域。报告两个 PID 并进入监视器 | PASS |

**RCU 用例的关键顺序**

1. 父线程和另一个旧读者都保存 v1，值为 42。写者复制并发布值为 84 的 v2，随后阻塞在宽限期内。
2. 新读者看到 v2，并在读区内等待 v1 已回收的通知。如果写者错误地等待所有新读者，这一步会导致测试超时。
3. 父线程嵌套读到 v2，让另一位旧读者退出，再退出内层读区。此时检查写者仍在睡眠，父线程先前保存的 v1 仍为 42。
4. 父线程退出最外层读区，写者才能释放 v1 并通知新读者。新读者再次验证 v2 后退出。父线程将指针置空，在无读者的宽限期后释放 v2。

若需手动查看等待链，执行 `make clean && make qemu DEFS=-DTEST_DEADLOCK`，在 `K>` 输入 `help`。退出 QEMU 可依次按 Ctrl+A 和 X。切换宏前需执行 `make clean`，避免复用上次构建的目标文件。

默认镜像检查到 `init check memory pass.` 为止。单独运行至关机时，原始提交 `45f60ab` 和扩展版均在 `init_main` 返回后触发框架的 `initproc exit` 保护。此处保留原有退出逻辑。评分脚本只覆盖下面的两个基础模块，扩展用例单独验证。

### 基础模块

- **编译**：`make` 成功生成 `bin/ucore.img`。
- **评分（`make grade`）**：注入 lab7 单元测试后，**条件变量 PASS（50/50）、哲学家管程 PASS（50/50），Total Score 100/100**。
- **运行（`make qemu`）**：`check_sync()` 先跑基于信号量的哲学家，再跑基于管程+条件变量的哲学家，两个版本都能在「思考/进餐」间正常循环，无相邻哲学家同时进餐、无死锁，最后全部退出。完整串口日志见 `images/qemu_philosopher.log`。

关键输出节选（管程版哲学家）：

```text
I am No.0 philosopher_condvar
Iter 1, No.0 philosopher_condvar is thinking
Iter 1, No.0 philosopher_condvar is eating
Iter 1, No.2 philosopher_condvar is eating
Iter 1, No.3 philosopher_condvar is eating
...
```

**测试日志：** 完整串口输出见 `images/qemu_philosopher.log`（含信号量版与管程版两个版本的哲学家运行全过程）。

---

## 六、实验总结与收获

### 对操作系统的理解

1. 信号量、条件变量、管程三者的关系：信号量是底层同步原语（P/V），条件变量建立在信号量之上、表达「等待某个条件为真」，管程把共享变量 + 互斥 + 条件变量封装成一体，降低并发编程门槛。
2. 条件变量与信号量的本质区别：信号量有「值」（计数资源），条件变量无值、只是「等待/通知」原语，`cond_signal` 在无人等待时会丢失，而 `up` 会保留计数。
3. Hoare 管程的 `next`/`next_count` 机制：解决「signal 之后谁先进入管程」的问题——信号者让位给被唤醒者（signal-and-wait），避免被唤醒者还要重新竞争 mutex。

### AI 协作开发的经验

1. 同步互斥类的并发 bug（死锁、signal 丢失、mutex 重复释放）最难靠人肉看代码发现，靠注入式的单元测试（`test_lab7.c` 的 condition variable / philosopher 用例）能快速定位。
2. 管程/条件变量这种「有明确教科书伪代码」的内容，把伪代码直接写进提示词，AI 基本能一次翻译对；出错的多是「离开管程」这类边界交接（`next_count` 的判断）。
3. 回填前序实验代码（lab2~lab6）比写 lab7 本身还容易出错，要先把基础跑通（`make grade` 基线），再做增量改动。

---
