#include <rcu.h>
#include <proc.h>
#include <sem.h>
#include <sync.h>

static unsigned int epoch, readers[2];
static semaphore_t grace_period, drained;

void
rcu_init(void) {
    sem_init(&grace_period, 1);
    sem_init(&drained, 0);
}

void
rcu_read_lock(void) {
    bool intr;
    local_intr_save(intr);
    if (current->rcu_depth++ == 0) {
        current->rcu_epoch = epoch;
        readers[epoch]++;
    }
    local_intr_restore(intr);
}

void
rcu_read_unlock(void) {
    bool intr;
    local_intr_save(intr);
    assert(current->rcu_depth > 0);
    if (--current->rcu_depth == 0) {
        unsigned int e = current->rcu_epoch;
        assert(readers[e] > 0);
        if (--readers[e] == 0 && e != epoch) {
            up(&drained);
        }
    }
    local_intr_restore(intr);
}

void
synchronize_rcu(void) {
    assert(current->rcu_depth == 0);
    // A second writer must not reuse a counter until the first has drained it.
    down(&grace_period);
    bool intr;
    local_intr_save(intr);
    unsigned int old = epoch;
    epoch ^= 1;
    bool pending = readers[old] != 0;
    local_intr_restore(intr);
    // If the last old reader has already signalled, down consumes its token.
    if (pending) {
        down(&drained);
    }
    up(&grace_period);
}
