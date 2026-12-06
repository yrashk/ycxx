// CHECKS: low-bytes-0x3ff0000000000000ull low-bytes-0xc0000000ull from-low-bytes-3
// CHECKS: from-low-bytes-1 from-low-bytes-1-2 grid-cell-0-0 bit-cast mixed-head-0 bytes-b
// CHECKS: top-byte
#include "../coverage-checks.h"
// [bit.cast]: an array member contributes its elements' bytes in order. These are the shapes
// libycxx's <charconv> casts between a floating value and its object representation, including
// a class template specialization and a local class of a function template, at run time and in
// constant evaluation (#1140).
template<class T>
struct Bytes {
  unsigned char b[sizeof(T)];
};

template<class T>
constexpr int top_byte(T value) {
  struct bytes {
    unsigned char b[sizeof(T)];
  };
  bytes in = __builtin_bit_cast(bytes, value);
  return in.b[sizeof(T) - 1];
}

struct Grid {
  unsigned short cell[2][2];
};

struct Mixed {
  unsigned char head[2];
  unsigned short middle;
  unsigned int tail;
};

template<class T>
constexpr unsigned long long low_bytes(T value) {
  Bytes<T> in = __builtin_bit_cast(Bytes<T>, value);
  unsigned long long r = 0;
  for (int i = 0; i < int(sizeof(T)); ++i) r |= static_cast<unsigned long long>(in.b[i]) << (8 * i);
  return r;
}

template<class T>
constexpr T from_low_bytes(unsigned long long bits) {
  Bytes<T> out;
  for (int i = 0; i < int(sizeof(T)); ++i) out.b[i] = static_cast<unsigned char>(bits >> (8 * i));
  return __builtin_bit_cast(T, out);
}

using Coverage = ycxx_test::Checks<10>;

constexpr int check(unsigned int bias, Coverage* checks = nullptr) {
  // The native targets store these little-endian.
  if (Coverage::fail_if(checks, "low-bytes-0x3ff0000000000000ull", bool(low_bytes(1.0) != 0x3ff0000000000000ull)) && !checks) return 1;
  if (Coverage::fail_if(checks, "low-bytes-0xc0000000ull", bool(low_bytes(-2.0f) != 0xc0000000ull)) && !checks) return 2;
  if (Coverage::fail_if(checks, "from-low-bytes-3", bool(from_low_bytes<double>(0x4008000000000000ull) != 3.0)) && !checks) return 3;
  if (Coverage::fail_if(checks, "from-low-bytes-1", bool(from_low_bytes<float>(0x3f800000ull + bias) == 1.0f)) && !checks) return 4;
  if (Coverage::fail_if(checks, "from-low-bytes-1-2", bool(from_low_bytes<float>(0x3f800000ull + bias - 1) != 1.0f)) && !checks) return 5;

  unsigned long long word = 0x0123456789abcdefull + bias;
  Grid grid = __builtin_bit_cast(Grid, word);
  if (Coverage::fail_if(checks, "grid-cell-0-0", bool(grid.cell[0][0] != (word & 0xffff) || grid.cell[0][1] != ((word >> 16) & 0xffff) ||
      grid.cell[1][0] != ((word >> 32) & 0xffff) || grid.cell[1][1] != (word >> 48))) && !checks) return 6;
  if (Coverage::fail_if(checks, "bit-cast", bool(__builtin_bit_cast(unsigned long long, grid) != word)) && !checks) return 7;

  Mixed mixed = __builtin_bit_cast(Mixed, grid);
  if (Coverage::fail_if(checks, "mixed-head-0", bool(mixed.head[0] != (word & 0xff) || mixed.head[1] != ((word >> 8) & 0xff) ||
      mixed.middle != ((word >> 16) & 0xffff) || mixed.tail != (word >> 32))) && !checks) return 8;
  Bytes<unsigned long long> bytes = __builtin_bit_cast(Bytes<unsigned long long>, mixed);
  for (int i = 0; i < 8; ++i)
    if (Coverage::fail_if(checks, "bytes-b", bool(bytes.b[i] != ((word >> (8 * i)) & 0xff))) && !checks) return 9 + i;
  if (Coverage::fail_if(checks, "top-byte", bool(top_byte(1.0) != 0x3f || top_byte(-2.0f) != 0xc0)) && !checks) return 17;
  return 0;
}

static_assert(check(1) == 0);

int main(int argc, char**) {
  Coverage checks;
  const int status = check(static_cast<unsigned int>(argc), &checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
