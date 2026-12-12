#include <stdatomic.h>

int main(void) {
    volatile atomic_uint total;
    atomic_init(&total, 11U);
    if (atomic_load_explicit(&total, memory_order_relaxed) != 11U)
        return 1;

    atomic_store_explicit(&total, 17U, memory_order_release);
    if (atomic_exchange_explicit(&total, 21U, memory_order_acq_rel) != 17U)
        return 2;
    if (atomic_fetch_add_explicit(&total, 3U, memory_order_relaxed) != 21U)
        return 3;
    if (atomic_load_explicit(&total, memory_order_acquire) != 24U)
        return 4;

    atomic_flag ready = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&ready))
        return 5;
    if (!atomic_flag_test_and_set_explicit(&ready, memory_order_acquire))
        return 6;
    atomic_flag_clear_explicit(&ready, memory_order_release);
    return atomic_flag_test_and_set(&ready);
}
