// CHECKS: unsigned-byte signed-byte halfword enum-atomics
#include "../coverage-checks.h"
// GNU __atomic builtins on naturally aligned 1- and 2-byte integers and enumerations, with each
// memory order ([atomics.order]; docs/EXTENSIONS.md). Single-threaded: the old and new values,
// the expected-value update of a failed compare-exchange, wrapping at the object width, signed
// values, and neighbouring bytes the accesses leave alone.
// EXIT: 0
static_assert(__atomic_always_lock_free(1, nullptr) && __atomic_always_lock_free(2, nullptr));
static_assert(__atomic_always_lock_free(sizeof(short), 0) && __atomic_always_lock_free(sizeof(char16_t), 0));

// A small bitmask enumeration updated by an atomic OR, as a stream state could be.
enum Flags : unsigned char { none = 0, low = 1, high = 0x80 };

// Each access touches only its own byte or halfword.
struct Bytes {
  unsigned char before = 0x11;
  unsigned char cell = 0;
  unsigned short half = 0;
  unsigned char after[4] = {0x22, 0x33, 0x44, 0x55};
};

bool neighbours_intact(const Bytes& b) {
  return b.before == 0x11 && b.after[0] == 0x22 && b.after[1] == 0x33 && b.after[2] == 0x44 && b.after[3] == 0x55;
}

int byte_status() {
  Bytes b;
  __atomic_store_n(&b.cell, 0xf0, __ATOMIC_RELEASE);
  if (__atomic_load_n(&b.cell, __ATOMIC_ACQUIRE) != 0xf0) return 1;
  __atomic_store_n(&b.cell, 0xfe, __ATOMIC_SEQ_CST);
  if (__atomic_load_n(&b.cell, __ATOMIC_CONSUME) != 0xfe) return 2;
  if (__atomic_fetch_add(&b.cell, 3, __ATOMIC_RELAXED) != 0xfe || b.cell != 1) return 3;  // wraps at 8 bits
  if (__atomic_sub_fetch(&b.cell, 2, __ATOMIC_SEQ_CST) != 0xff) return 4;
  if (__atomic_and_fetch(&b.cell, 0x3c, __ATOMIC_ACQUIRE) != 0x3c) return 5;
  if (__atomic_fetch_or(&b.cell, 0xc0, __ATOMIC_ACQ_REL) != 0x3c || b.cell != 0xfc) return 6;
  if (__atomic_xor_fetch(&b.cell, 0xff, __ATOMIC_RELAXED) != 0x03) return 7;
  if (__atomic_exchange_n(&b.cell, 0x80, __ATOMIC_SEQ_CST) != 0x03) return 8;
  unsigned char expected = 0x7f;
  if (__atomic_compare_exchange_n(&b.cell, &expected, 9, false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return 9;
  if (expected != 0x80) return 10;
  if (!__atomic_compare_exchange_n(&b.cell, &expected, 0xaa, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return 11;
  if (b.cell != 0xaa || !neighbours_intact(b) || b.half != 0) return 12;
  return 0;
}

int signed_byte_status() {
  signed char c = 0;
  __atomic_store_n(&c, -2, __ATOMIC_RELAXED);
  if (__atomic_load_n(&c, __ATOMIC_RELAXED) != -2) return 21;
  if (__atomic_add_fetch(&c, -127, __ATOMIC_SEQ_CST) != 127) return 22;  // -129 wraps to 127
  if (__atomic_fetch_add(&c, 1, __ATOMIC_SEQ_CST) != 127 || c != -128) return 23;
  signed char expected = -128;
  if (!__atomic_compare_exchange_n(&c, &expected, -1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 24;
  expected = 1;
  if (__atomic_compare_exchange_n(&c, &expected, 5, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 25;
  if (expected != -1 || c != -1) return 26;  // the failure writes the observed value
  char plain = 'a';
  if (__atomic_exchange_n(&plain, 'z', __ATOMIC_ACQ_REL) != 'a' || plain != 'z') return 27;
  return 0;
}

int halfword_status() {
  Bytes b;
  __atomic_store_n(&b.half, 0xfedc, __ATOMIC_RELEASE);
  if (__atomic_load_n(&b.half, __ATOMIC_SEQ_CST) != 0xfedc) return 31;
  if (__atomic_fetch_add(&b.half, 0x0125, __ATOMIC_RELAXED) != 0xfedc || b.half != 1) return 32;  // wraps
  if (__atomic_fetch_sub(&b.half, 2, __ATOMIC_RELEASE) != 1 || b.half != 0xffff) return 33;
  if (__atomic_and_fetch(&b.half, 0x0ff0, __ATOMIC_SEQ_CST) != 0x0ff0) return 34;
  if (__atomic_or_fetch(&b.half, 0xf00f, __ATOMIC_RELAXED) != 0xffff) return 35;
  if (__atomic_fetch_xor(&b.half, 0x00ff, __ATOMIC_ACQUIRE) != 0xffff || b.half != 0xff00) return 36;
  if (b.cell != 0 || !neighbours_intact(b)) return 37;

  short s = 0;
  __atomic_store_n(&s, -300, __ATOMIC_SEQ_CST);
  short expected = -300;
  if (!__atomic_compare_exchange_n(&s, &expected, -1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 38;
  expected = 0x7fff;
  if (__atomic_compare_exchange_n(&s, &expected, 0, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) return 39;
  if (expected != -1) return 40;
  if (__atomic_add_fetch(&s, 1, __ATOMIC_RELAXED) != 0) return 41;
  if (__atomic_sub_fetch(&s, 0x7fff, __ATOMIC_RELAXED) != -0x7fff) return 42;

  char16_t unit = u'a';
  if (__atomic_exchange_n(&unit, u'\xe9', __ATOMIC_SEQ_CST) != u'a' || unit != u'\xe9') return 43;
  return 0;
}

int enum_status() {
  Flags f = none;
  if (__atomic_or_fetch(&f, low, __ATOMIC_RELAXED) != low) return 51;
  if (__atomic_fetch_or(&f, high, __ATOMIC_RELAXED) != low || f != Flags(low | high)) return 52;
  Flags expected = Flags(low | high);
  if (!__atomic_compare_exchange_n(&f, &expected, none, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 53;
  if (__atomic_load_n(&f, __ATOMIC_ACQUIRE) != none) return 54;
  return 0;
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  if (int code = byte_status(); !checks.check("unsigned-byte", code == 0)) return code;
  if (int code = signed_byte_status(); !checks.check("signed-byte", code == 0)) return code;
  if (int code = halfword_status(); !checks.check("halfword", code == 0)) return code;
  if (int code = enum_status(); !checks.check("enum-atomics", code == 0)) return code;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
