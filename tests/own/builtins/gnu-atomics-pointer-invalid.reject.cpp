// GNU __atomic_* builtins on pointer types reject const-qualified destinations,
// cv-mismatched expected pointers in compare_exchange, and pointer fetch_add.
void bad_pointer_atomics(int* const* cp, int** p, const int** e_cv, int* const* e_const, int* v) {
  __atomic_store_n(cp, v, __ATOMIC_RELEASE); //! error
  (void)__atomic_exchange_n(cp, v, __ATOMIC_ACQ_REL); //! error
  (void)__atomic_compare_exchange_n(cp, p, v, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE); //! error
  (void)__atomic_compare_exchange_n(p, e_cv, v, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE); //! error
  (void)__atomic_compare_exchange_n(p, e_const, v, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE); //! error
  (void)__atomic_fetch_add(p, 1, __ATOMIC_RELAXED); //! error
}
