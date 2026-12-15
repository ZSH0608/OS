#include <sync_check.h>
#include <proc.h>
#include <sync.h>
#include <stdio.h>
#include <kmonitor.h>

// panic() shuts down this port via SBI. Preserve the scene for inspection.
static __noreturn void
stop_in_monitor(void) {
    intr_disable();
    for (;;) {
        kmonitor(NULL);
    }
}

static __noreturn void
violation(const char *kind, const char *name, struct proc_struct *owner) {
    cprintf("[sync] %s: %s, pid=%d, owner=%d\n", kind, name,
            current->pid, owner == NULL ? -1 : owner->pid);
    stop_in_monitor();
}

void
checked_mutex_init(checked_mutex_t *lock, const char *name) {
    sem_init(&lock->sem, 1);
    lock->name = name;
    lock->owner = NULL;
}

// The existing graph is acyclic. Only the pending edge can close a cycle.
static void
check_cycle(void) {
    struct proc_struct *p = current;
    while (p->waiting_on != NULL) {
        p = p->waiting_on->owner;
        if (p == current) {
            cprintf("[sync] deadlock: circular wait\n");
            do {
                checked_mutex_t *lock = p->waiting_on;
                cprintf("  pid=%d waits for %s held by pid=%d\n",
                        p->pid, lock->name, lock->owner->pid);
                p = lock->owner;
            } while (p != current);
            stop_in_monitor();
        }
    }
}

void
checked_lock(checked_mutex_t *lock) {
    bool intr;
    local_intr_save(intr);
    if (lock->owner == current) {
        violation("recursive lock", lock->name, current);
    }
    if (lock->owner != NULL) {
        current->waiting_on = lock;
        check_cycle();
        down(&lock->sem);
        assert(lock->owner == current && current->waiting_on == NULL);
    } else {
        down(&lock->sem);
        lock->owner = current;
    }
    current->sync_holds++;
    local_intr_restore(intr);
}

void
checked_unlock(checked_mutex_t *lock) {
    bool intr;
    local_intr_save(intr);
    if (lock->owner != current) {
        violation("invalid unlock", lock->name, lock->owner);
    }
    current->sync_holds--;
    // up() passes the token directly to the FIFO head. Transfer ownership
    // now, even if the new owner doesn't run until much later.
    wait_t *first = wait_queue_first(&lock->sem.wait_queue);
    lock->owner = first == NULL ? NULL : first->proc;
    if (first != NULL) {
        assert(first->proc->waiting_on == lock);
        first->proc->waiting_on = NULL;
    }
    up(&lock->sem);
    local_intr_restore(intr);
}

void
cs_enter(critical_section_t *cs) {
    bool intr;
    local_intr_save(intr);
    if (cs->inside != NULL) {
        violation(cs->inside == current ? "recursive entry" : "critical section overlap",
                  cs->name, cs->inside);
    }
    cs->inside = current;
    current->sync_holds++;
    local_intr_restore(intr);
}

void
cs_leave(critical_section_t *cs) {
    bool intr;
    local_intr_save(intr);
    if (cs->inside != current) {
        violation("invalid leave", cs->name, cs->inside);
    }
    cs->inside = NULL;
    current->sync_holds--;
    local_intr_restore(intr);
}
