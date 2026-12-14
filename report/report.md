---
noteId: "f596aa70f7d611f19c941b29bc9fb9c3"
tags: []

---

# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 7: 同步互斥 |
| **小组成员** | 2413157-张书晗、2411514-蒲富坤 |
| **完成日期** | 2026-12-14 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2411514-蒲富坤 | 功能模块一（条件变量）、功能模块二（基于管程的哲学家就餐）及实验报告 |
| 2413157-张书晗 | 功能模块三（内核同步基础设施理解题） |

---

## 一、实验目的

1. 理解操作系统的同步互斥设计实现；
2. 理解底层支撑技术：禁用中断、定时器、等待队列；
3. 理解 ucore 中信号量（semaphore）机制的具体实现；
4. 理解管程（monitor）机制，在 ucore 内核中增加基于管程的条件变量（condition variable）支持；
5. 了解经典进程同步问题（哲学家就餐问题），并能用同步机制解决。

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

**负责人：** 2413157-张书晗

本模块为理解题，不修改代码。以「线程 A 执行 `down(&sem)` 时资源不可用而阻塞，随后线程 B 执行 `up(&sem)`」为例，分析如下：

1. **`semaphore_t` 承担什么作用？** 它是同步互斥的核心原语，封装了「资源计数」`value` 和「等待队列」`wait_queue`。`value` 表示当前可用资源数（正值=还有资源，≤0=无资源/有等待者）；`wait_queue` 记录所有因申请该资源而睡眠的线程。`down`/`up` 分别对它做 P/V 操作。

2. **`wait_queue_t` 承担什么作用？** 它是一个链表头，把「等待同一资源的线程」组织成队列。每个等待线程用一个 `wait_t` 节点挂在上面（`wait_link`），并记录它属于哪个进程、以什么 `wait_state` 睡眠。`up` 唤醒时正是从这里取出队首等待者。

3. **`down()` 为什么可能导致线程阻塞？** `down`（P 操作）先关中断检查 `sem->value`：若 `value>0` 直接 `value--` 返回，不阻塞；若 `value<=0` 说明资源被占尽，就把当前进程通过 `wait_current_set` 挂进 `wait_queue`、置 `PROC_SLEEPING`、记下 `wait_state`，然后调用 `schedule()` 让出 CPU——线程 A 就此阻塞。

4. **`up()` 为什么可能导致等待线程被唤醒？** `up`（V 操作）先关中断检查 `wait_queue`：若队列空，`value++` 保留资源即可；若队列非空，则 `wakeup_wait` 取出队首等待者，设置其 `wakeup_flags`，并 `wakeup_proc` 把它置为 `PROC_RUNNABLE`、放进运行队列——线程 B 的 `up` 就唤醒了线程 A。

5. **被唤醒的线程为什么还需要经过调度才能继续运行？** `wakeup_proc` 只是把线程 A 的状态改成 `PROC_RUNNABLE` 并加入运行队列，**并没有立即把 CPU 切给它**。线程 A 真正继续执行，要等调度器某次 `schedule()` 选中它，再经 `proc_run` 上下文切换回来。这体现了「唤醒（ready）≠ 立即运行（running）」，二者之间隔着一个调度点。

---

## 五、测试与验证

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
