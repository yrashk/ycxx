// GNU __atomic_* builtins on pointer types reject const-qualified destinations
// and const-qualified expected pointers in compare_exchange.
void bad_pointer_atomics(int* const* cp, int** p, int* const* e_const, int* v) {
  __atomic_store_n(cp, v, __ATOMIC_RELEASE); //! error
  (void)__atomic_exchange_n(cp, v, __ATOMIC_ACQ_REL); //! error
  (void)__atomic_compare_exchange_n(cp, p, v, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE); //! error
  (void)__atomic_compare_exchange_n(p, e_const, v, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE); //! error
}
