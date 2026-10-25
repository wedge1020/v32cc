/* <stdatomic.h> on top of the __atomic builtins.  The console has one CPU and no interrupts, so these are
 * ordinary read-modify-write sequences; the memory order arguments are accepted and ignored. */
#ifndef _STDATOMIC_H
#define _STDATOMIC_H

typedef enum {
    memory_order_relaxed, memory_order_consume, memory_order_acquire,
    memory_order_release, memory_order_acq_rel, memory_order_seq_cst
} memory_order;

typedef int atomic_int;
typedef unsigned atomic_uint;
typedef int atomic_bool;
typedef int atomic_flag;
#define ATOMIC_VAR_INIT(v) (v)
#define ATOMIC_FLAG_INIT 0

#define atomic_load(p) __atomic_load_n((p), 5)
#define atomic_load_explicit(p, mo) __atomic_load_n((p), (mo))
#define atomic_store(p, v) __atomic_store_n((p), (v), 5)
#define atomic_store_explicit(p, v, mo) __atomic_store_n((p), (v), (mo))
#define atomic_exchange(p, v) __atomic_exchange_n((p), (v), 5)
#define atomic_fetch_add(p, v) __atomic_fetch_add((p), (v), 5)
#define atomic_fetch_sub(p, v) __atomic_fetch_sub((p), (v), 5)
#define atomic_fetch_and(p, v) __atomic_fetch_and((p), (v), 5)
#define atomic_fetch_or(p, v) __atomic_fetch_or((p), (v), 5)
#define atomic_fetch_xor(p, v) __atomic_fetch_xor((p), (v), 5)
#define atomic_compare_exchange_strong(p, e, d) __atomic_compare_exchange_n((p), (e), (d), 0, 5, 5)
#define atomic_compare_exchange_weak(p, e, d) __atomic_compare_exchange_n((p), (e), (d), 1, 5, 5)
#define atomic_flag_test_and_set(p) __atomic_test_and_set((p), 5)
#define atomic_flag_clear(p) __atomic_clear((p), 5)
#define atomic_thread_fence(mo) __atomic_thread_fence(mo)
#define atomic_signal_fence(mo) __atomic_signal_fence(mo)

#endif
