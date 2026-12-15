#ifndef __KERN_SYNC_SYNC_CHECK_H__
#define __KERN_SYNC_SYNC_CHECK_H__

#include <sem.h>

// Only single-owner locks have unambiguous wait-for edges.
typedef struct checked_mutex {
    semaphore_t sem;
    const char *name;
    struct proc_struct *owner;
} checked_mutex_t;

void checked_mutex_init(checked_mutex_t *lock, const char *name);
void checked_lock(checked_mutex_t *lock);
void checked_unlock(checked_mutex_t *lock);

// One marker per logical critical section, independent of the protecting lock.
typedef struct {
    const char *name;
    struct proc_struct *inside;
} critical_section_t;

void cs_enter(critical_section_t *cs);
void cs_leave(critical_section_t *cs);

#endif
