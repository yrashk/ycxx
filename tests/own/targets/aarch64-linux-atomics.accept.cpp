// #2004, GNU atomics on aarch64-linux-gnu: the memory-order macros, the lock-free queries in
// constant evaluation, and each built-in on 1-, 2-, 4- and 8-byte integers and enumerations, as on
// the other targets ([atomics.order]; docs/EXTENSIONS.md). Checked against GCC's aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target

// The memory orders, usable in #if as libycxx's streams and locales need them.
#if !defined(__ATOMIC_RELAXED) || __ATOMIC_RELAXED != 0 || __ATOMIC_CONSUME != 1 || __ATOMIC_ACQUIRE != 2 || \
    __ATOMIC_RELEASE != 3 || __ATOMIC_ACQ_REL != 4 || __ATOMIC_SEQ_CST != 5
#error wrong GNU memory-order macros
#endif

// libycxx's ATOMIC_*_LOCK_FREE: every type is always lock free, as GCC's aarch64-linux-gnu says.
#if __GCC_ATOMIC_BOOL_LOCK_FREE != 2 || __GCC_ATOMIC_CHAR_LOCK_FREE != 2 || __GCC_ATOMIC_CHAR8_T_LOCK_FREE != 2 || \
    __GCC_ATOMIC_CHAR16_T_LOCK_FREE != 2 || __GCC_ATOMIC_CHAR32_T_LOCK_FREE != 2 ||                            \
    __GCC_ATOMIC_WCHAR_T_LOCK_FREE != 2 || __GCC_ATOMIC_SHORT_LOCK_FREE != 2 || __GCC_ATOMIC_INT_LOCK_FREE != 2 || \
    __GCC_ATOMIC_LONG_LOCK_FREE != 2 || __GCC_ATOMIC_LLONG_LOCK_FREE != 2 || __GCC_ATOMIC_POINTER_LOCK_FREE != 2
#error wrong GNU lock-free macros
#endif
static_assert(__GCC_ATOMIC_INT_LOCK_FREE == 2 && __atomic_always_lock_free(sizeof(int), nullptr));

// The widths AArch64 accesses natively are always lock free; size 3 is not.
static_assert(__atomic_always_lock_free(1, nullptr) && __atomic_always_lock_free(2, nullptr));
static_assert(__atomic_always_lock_free(4, nullptr) && __atomic_always_lock_free(8, nullptr));
static_assert(!__atomic_always_lock_free(3, nullptr));
static_assert(__atomic_always_lock_free(sizeof(long), 0) && __atomic_always_lock_free(sizeof(void*), 0));
constexpr bool lock_free_in_function() { return __atomic_always_lock_free(sizeof(int), nullptr); }
static_assert(lock_free_in_function());

// The built-ins take the target's types: `char` and `wchar_t` are unsigned here.
void result_types(char* c, wchar_t* w, long* l, short* h) {
  auto loaded = __atomic_load_n(c, __ATOMIC_RELAXED);
  auto added = __atomic_fetch_add(w, 1, __ATOMIC_RELAXED);
  auto exchanged = __atomic_exchange_n(l, 1L, __ATOMIC_RELAXED);
  short expected = 0;
  auto swapped = __atomic_compare_exchange_n(h, &expected, 1, false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
  static_assert(__is_same(decltype(loaded), char) && __is_same(decltype(added), wchar_t));
  static_assert(__is_same(decltype(exchanged), long) && __is_same(decltype(swapped), bool));
}

// libycxx's stream state: a bitmask enumeration updated by an atomic OR (hosted/ios.hpp).
enum State : unsigned { good = 0, bad = 1, eof = 2, fail = 4 };

struct Stream {
  State state = good;
  long count = 0;
  State load() const { return __atomic_load_n(&state, __ATOMIC_RELAXED); }
  void store(State s) { __atomic_store_n(&state, s, __ATOMIC_RELAXED); }
  State add(State s) { return __atomic_or_fetch(&state, s, __ATOMIC_RELAXED); }
  long gcount() const { return __atomic_load_n(&count, __ATOMIC_RELAXED); }
};

unsigned char narrow(unsigned char* b, unsigned short* h) {
  __atomic_store_n(b, 1, __ATOMIC_RELEASE);
  unsigned char expected = 1;
  __atomic_compare_exchange_n(b, &expected, 2, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
  __atomic_fetch_sub(h, 1, __ATOMIC_SEQ_CST);
  return __atomic_exchange_n(b, expected, __ATOMIC_ACQ_REL) + __atomic_add_fetch(h, 3, __ATOMIC_CONSUME);
}

int word(int* p) {
  int old = __atomic_fetch_add(p, 2, __ATOMIC_SEQ_CST);
  __atomic_fetch_and(p, 0xff, __ATOMIC_RELAXED);
  __atomic_fetch_xor(p, 0x0f, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  return old + __atomic_load_n(p, __ATOMIC_ACQUIRE) + __atomic_sub_fetch(p, 1, __ATOMIC_RELEASE);
}

long long doubleword(long long* p, unsigned long* q) {
  long long expected = 0;
  if (!__atomic_compare_exchange_n(p, &expected, 7LL, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
    __atomic_store_n(p, expected, __ATOMIC_SEQ_CST);
  __atomic_or_fetch(q, 1UL, __ATOMIC_RELAXED);
  __atomic_xor_fetch(q, 2UL, __ATOMIC_RELAXED);
  __atomic_and_fetch(q, ~0UL, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  return __atomic_exchange_n(p, 0LL, __ATOMIC_SEQ_CST) + long(__atomic_fetch_or(q, 4UL, __ATOMIC_RELAXED));
}

State update(Stream& s) {
  s.store(eof);
  State expected = eof;
  __atomic_compare_exchange_n(&s.state, &expected, fail, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
  return State(s.add(bad) | s.load() | State(s.gcount() != 0));
}

// In a template, checked when instantiated.
template <class T> T fetch_twice(T* p) { return __atomic_fetch_add(p, T(1), __ATOMIC_RELAXED) + __atomic_add_fetch(p, T(1), __ATOMIC_RELAXED); }
long instantiate(unsigned* u, long* l) { return fetch_twice(u) + fetch_twice(l); }
