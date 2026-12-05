// #328: `__builtin_clear_padding(p)` zeroes the bits of `*p` that are no member's value: padding
// between and after members, unnamed and unused bit-field bits, an empty class's byte, the bits no
// union member uses, and x87 `long double`'s 6 tail bytes. It keeps every value bit, `bool`'s and
// `nullptr_t`'s whole bytes included. GCC 16.2 and Clang 23.1.5 print the same bytes here. Clang
// leaves a top-level array pointee alone; GCC and ycxx clear it (docs/compatibility.toml,
// clear-padding-array), so the arrays below are members. Unnamed and `bool` bit-fields, whose
// unused bits are padding too, wait for #307.
// EXIT: 0
#include <string.h>

struct IC { int a; char c; };
struct BF { unsigned a : 3; unsigned char b; };
union U { char c; int i; };
union U2 { char c; short s[3]; };
union UB { struct { char c; int i; } s; int j[2]; };
struct Nest { char c; IC ic; };
struct alignas(16) Al { int x; };
struct MA { IC a[2]; };
struct Empty {};
struct E2 { Empty e; int i; };
struct D : IC { char d; };
struct EM { [[no_unique_address]] Empty e; char c; int i; };
struct LD { long double d; };

static int failures;

// Storage aligned for every type below. Each expected byte is written as `\xff` or `\0`.
static Al storage[2];

template <class T>
void check(const char* expected) {
  unsigned char* raw = reinterpret_cast<unsigned char*>(storage);
  memset(raw, 0xff, sizeof(T));
  __builtin_clear_padding(reinterpret_cast<T*>(raw));
  if (memcmp(raw, expected, sizeof(T)) != 0) ++failures;
}

int main() {
  check<int>("\xff\xff\xff\xff");
  check<bool>("\xff");
  check<decltype(nullptr)>("\xff\xff\xff\xff\xff\xff\xff\xff");
  check<IC>("\xff\xff\xff\xff\xff\0\0\0");
  check<BF>("\x07\xff\0\0");
  check<U>("\xff\xff\xff\xff");
  check<U2>("\xff\xff\xff\xff\xff\xff");
  check<UB>("\xff\xff\xff\xff\xff\xff\xff\xff");
  check<Nest>("\xff\0\0\0\xff\xff\xff\xff\xff\0\0\0");
  check<Al>("\xff\xff\xff\xff\0\0\0\0\0\0\0\0\0\0\0\0");
  check<MA>("\xff\xff\xff\xff\xff\0\0\0\xff\xff\xff\xff\xff\0\0\0");
  check<Empty>("\0");
  check<E2>("\0\0\0\0\xff\xff\xff\xff");
  check<D>("\xff\xff\xff\xff\xff\0\0\0\xff\0\0\0");
  check<EM>("\xff\0\0\0\xff\xff\xff\xff");
#if defined(__x86_64__)
  check<LD>("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\0\0\0\0\0\0");
#endif

  // Through a variable, with values kept, as `atomic<T>` clears its operands.
  IC v;
  memset(&v, 0xaa, sizeof v);
  v.a = 7;
  v.c = 'x';
  __builtin_clear_padding(&v);
  const unsigned char* b = reinterpret_cast<const unsigned char*>(&v);
  if (v.a != 7 || v.c != 'x' || b[5] != 0 || b[6] != 0 || b[7] != 0) ++failures;
  return failures;
}
