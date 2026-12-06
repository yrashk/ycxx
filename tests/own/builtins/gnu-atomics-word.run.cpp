// CHECKS: word-atomics compare-exchange enum-atomics
#include "../coverage-checks.h"
// GNU __atomic builtins on naturally aligned 4-byte integers and enumerations, with each memory
// order ([atomics.order]; docs/EXTENSIONS.md). Single-threaded: the old and new values, the
// expected-value update of a failed compare-exchange, and modular arithmetic.
// EXIT: 0
static_assert(__ATOMIC_RELAXED == 0 && __ATOMIC_CONSUME == 1 && __ATOMIC_ACQUIRE == 2);
static_assert(__ATOMIC_RELEASE == 3 && __ATOMIC_ACQ_REL == 4 && __ATOMIC_SEQ_CST == 5);
static_assert(__atomic_always_lock_free(4, nullptr) && !__atomic_always_lock_free(3, nullptr));

// The stream state of <ios>: a bitmask enumeration updated by an atomic OR.
enum State : unsigned { good = 0, bad = 1, eof = 2, fail = 4 };

struct Stream {
  State state = good;
  State load() const { return __atomic_load_n(&state, __ATOMIC_RELAXED); }
  State add(State s) { return __atomic_or_fetch(&state, s, __ATOMIC_RELAXED); }
};

int word_status() {
  unsigned word = 0;
  __atomic_store_n(&word, 0x84a51239u, __ATOMIC_RELEASE);
  if (__atomic_load_n(&word, __ATOMIC_ACQUIRE) != 0x84a51239u) return 1;
  if (__atomic_load_n(&word, __ATOMIC_CONSUME) != 0x84a51239u) return 2;
  if (__atomic_exchange_n(&word, 13u, __ATOMIC_ACQ_REL) != 0x84a51239u) return 3;
  if (__atomic_fetch_add(&word, 0xfffffff0u, __ATOMIC_RELAXED) != 13u) return 4;
  if (__atomic_load_n(&word, __ATOMIC_SEQ_CST) != 0xfffffffdu) return 5;  // wraps at 32 bits
  if (__atomic_add_fetch(&word, 5u, __ATOMIC_SEQ_CST) != 2u) return 6;
  if (__atomic_fetch_sub(&word, 3u, __ATOMIC_RELEASE) != 2u || word != 0xffffffffu) return 7;
  if (__atomic_and_fetch(&word, 0xf0f0u, __ATOMIC_ACQUIRE) != 0xf0f0u) return 8;
  if (__atomic_fetch_or(&word, 0x0f00u, __ATOMIC_ACQ_REL) != 0xf0f0u || word != 0xfff0u) return 9;
  if (__atomic_xor_fetch(&word, 0xff0fu, __ATOMIC_RELAXED) != 0x00ffu) return 10;
  if (__atomic_fetch_and(&word, 0x0ff0u, __ATOMIC_SEQ_CST) != 0x00ffu || word != 0x00f0u) return 11;
  if (__atomic_sub_fetch(&word, 0xf1u, __ATOMIC_RELAXED) != 0xffffffffu) return 12;
  if (__atomic_fetch_xor(&word, 0xffffu, __ATOMIC_RELAXED) != 0xffffffffu || word != 0xffff0000u) return 13;
  if (__atomic_or_fetch(&word, 1u, __ATOMIC_RELEASE) != 0xffff0001u) return 14;
  return 0;
}

int compare_exchange_status() {
  int value = -5;
  int expected = -5;
  if (!__atomic_compare_exchange_n(&value, &expected, 21, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 21;
  if (expected != -5 || value != 21) return 22;
  expected = 7;
  if (__atomic_compare_exchange_n(&value, &expected, 77, true, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return 23;
  if (expected != 21 || value != 21) return 24;  // the failure writes the observed value
  if (!__atomic_compare_exchange_n(&value, &expected, -1, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return 25;
  if (__atomic_fetch_add(&value, 1, __ATOMIC_RELAXED) != -1 || value != 0) return 26;
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  __atomic_thread_fence(__ATOMIC_RELAXED);
  return 0;
}

int enum_status() {
  Stream s;
  if (s.add(eof) != eof) return 31;
  if (s.add(fail) != State(eof | fail) || s.load() != State(eof | fail)) return 32;
  State expected = State(eof | fail);
  if (!__atomic_compare_exchange_n(&s.state, &expected, bad, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 33;
  if (__atomic_exchange_n(&s.state, good, __ATOMIC_SEQ_CST) != bad || s.load() != good) return 34;
  return 0;
}

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  if (int code = word_status(); !checks.check("word-atomics", code == 0)) return code;
  if (int code = compare_exchange_status(); !checks.check("compare-exchange", code == 0)) return code;
  if (int code = enum_status(); !checks.check("enum-atomics", code == 0)) return code;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
