#include <check_challenges.h>
#include <sync_check.h>
#include <rcu.h>
#include <proc.h>
#include <kmalloc.h>
#include <assert.h>
#include <stdio.h>

// Wait for an actual blocking point, independent of the scheduler's choice.
static void
wait_for_block(int pid) {
    struct proc_struct *p = find_proc(pid);
    assert(p != NULL);
    for (int i = 0; i < 100; i++) {
        if (p->state == PROC_SLEEPING && p->wait_state == WT_KSEM) {
            return;
        }
        do_sleep(1);
    }
    panic("pid=%d did not block", pid);
}

static checked_mutex_t a, b;
static critical_section_t shared = { .name = "shared" };

static int
contender(void *arg) {
#ifdef TEST_CS_OVERLAP
    cs_enter(&shared);  // deliberately bypass A
    panic("missed critical section overlap");
#endif
    checked_lock(&b);
    checked_lock(&a);
    cs_enter(&shared);
    cs_leave(&shared);
    checked_unlock(&a);
    checked_unlock(&b);
    return 0;
}

static void
check_mutex(void) {
    checked_mutex_init(&a, "A");
    checked_mutex_init(&b, "B");
    checked_lock(&a);
    cs_enter(&shared);
#ifdef TEST_RECURSION
    checked_lock(&a);
    panic("missed recursive lock");
#endif
    int pid = kernel_thread(contender, NULL, 0);
    assert(pid > 0);
    wait_for_block(pid);
    assert(find_proc(pid)->waiting_on == &a && b.owner == find_proc(pid));
#ifdef TEST_DEADLOCK
    checked_lock(&b);  // child holds B and is already waiting for A
    panic("missed circular wait");
#endif
    cs_leave(&shared);
    checked_unlock(&a);
    assert(do_wait(pid, NULL) == 0);
    assert(a.owner == NULL && b.owner == NULL && shared.inside == NULL);
    cprintf("[sync] contention and handoff PASS\n");
}

struct snapshot {
    int version, value;
};
static struct snapshot *published;
static semaphore_t release_old, reclaimed;

static int
old_reader(void *arg) {
    rcu_read_lock();
    const struct snapshot *p = rcu_dereference(published);
    down(&release_old);
    assert(p->version == 1 && p->value == 42);
    rcu_read_unlock();
    return 0;
}

static int
writer(void *arg) {
    struct snapshot *old = rcu_dereference(published);
    struct snapshot *next = kmalloc(sizeof(*next));
    assert(next != NULL);
    *next = *old;
    next->version++;
    next->value *= 2;
    rcu_assign_pointer(published, next);
    synchronize_rcu();
    kfree(old);
    cprintf("[rcu] reclaimed v1\n");
    up(&reclaimed);
    return 0;
}

static int
late_reader(void *arg) {
    rcu_read_lock();
    const struct snapshot *p = rcu_dereference(published);
    assert(p->version == 2 && p->value == 84);
    cprintf("[rcu] new reader sees v2\n");
    // Waiting for this reader in the first grace period would deadlock.
    down(&reclaimed);
    assert(p->version == 2 && p->value == 84);
    rcu_read_unlock();
    return 0;
}

static void
check_rcu(void) {
    sem_init(&release_old, 0);
    sem_init(&reclaimed, 0);
    struct snapshot *first = kmalloc(sizeof(*first));
    assert(first != NULL);
    *first = (struct snapshot){1, 42};
    rcu_assign_pointer(published, first);

    rcu_read_lock();
    const struct snapshot *saved = rcu_dereference(published);
    int early = kernel_thread(old_reader, NULL, 0);
    assert(early > 0);
    wait_for_block(early);
    int w = kernel_thread(writer, NULL, 0);
    assert(w > 0);
    wait_for_block(w);
    int r = kernel_thread(late_reader, NULL, 0);
    assert(r > 0);
    wait_for_block(r);
    rcu_read_lock();  // nest across the epoch change
    assert(rcu_dereference(published)->version == 2);
    up(&release_old);
    assert(do_wait(early, NULL) == 0);
    rcu_read_unlock();
    assert(find_proc(w)->state == PROC_SLEEPING);
    assert(saved->version == 1 && saved->value == 42);
    cprintf("[rcu] old reader still sees v1, writer blocked\n");
    rcu_read_unlock();

    assert(do_wait(w, NULL) == 0 && do_wait(r, NULL) == 0);
    struct snapshot *last = rcu_dereference(published);
    rcu_assign_pointer(published, NULL);
    synchronize_rcu();  // no readers, counter reused
    kfree(last);
    cprintf("[rcu] nested reads, grace period and cleanup PASS\n");
}

void
check_challenges(void) {
    check_mutex();
    check_rcu();
}
