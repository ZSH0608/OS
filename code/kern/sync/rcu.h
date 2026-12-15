#ifndef __KERN_SYNC_RCU_H__
#define __KERN_SYNC_RCU_H__

// Single-hart, thread context only. Readers may sleep and nest. Pointers
// obtained inside a read section expire at the outermost unlock.
void rcu_init(void);
void rcu_read_lock(void);
void rcu_read_unlock(void);

// Serialize updates to the same object separately. Never wait inside a read section.
void synchronize_rcu(void);
#define rcu_assign_pointer(p, v) __atomic_store_n(&(p), (v), __ATOMIC_RELEASE)
#define rcu_dereference(p)       __atomic_load_n(&(p), __ATOMIC_ACQUIRE)

#endif
