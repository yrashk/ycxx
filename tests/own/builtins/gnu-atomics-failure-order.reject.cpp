// #1293: a compare-exchange's failure is a load, so its order is neither release nor acq_rel
// ([atomics.types.operations]). A stronger one than success is fine (gnu-atomics-failure-order.run.cpp).
// XFAIL: clang,gcc Clang 23 warns (-Watomic-memory-ordering) and GCC 16 is silent; both accept it
bool release(int* s, int* cur) { return __atomic_compare_exchange_n(s, cur, 2, false, __ATOMIC_SEQ_CST, __ATOMIC_RELEASE); } //! error
bool acq_rel(int* s, int* cur) { return __atomic_compare_exchange_n(s, cur, 2, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQ_REL); } //! error
