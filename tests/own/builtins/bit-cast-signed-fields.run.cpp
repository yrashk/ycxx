// [bit.cast], [basic.fundamental] (#328): a signed integer has the bits of its unsigned
// counterpart, as a source, a destination and a class's field. libycxx's `<atomic>` compares an
// `atomic<int>`'s values as bytes this way (`__atomic_const_same`), at run time and in constant
// evaluation.
// EXIT: 0
struct Bytes { unsigned char b[4]; };
struct Halves { short low; signed char third; signed char top; };
struct Wide { long long value; };
struct Pair { unsigned int low; int high; };

constexpr int check(int bias) {
  const int minus = -2 + bias;  // 0xfffffffe
  const Bytes bytes = __builtin_bit_cast(Bytes, minus);
  if (bytes.b[0] != 0xfe || bytes.b[1] != 0xff || bytes.b[2] != 0xff || bytes.b[3] != 0xff) return 1;
  if (__builtin_bit_cast(int, bytes) != minus) return 2;

  const Halves halves = __builtin_bit_cast(Halves, minus);
  if (halves.low != -2 || halves.third != -1 || halves.top != -1) return 3;
  const Halves mixed{-1, 0, 1};
  if (__builtin_bit_cast(unsigned int, mixed) != 0x0100ffffu) return 4;
  if (__builtin_bit_cast(int, mixed) != 0x0100ffff) return 5;

  const Pair pair{0xffffffffu, -1 + bias};
  if (__builtin_bit_cast(Wide, pair).value != -1) return 6;
  const Wide wide{-3LL + bias};
  const Pair back = __builtin_bit_cast(Pair, wide);
  if (back.low != 0xfffffffdu || back.high != -1) return 7;
  return 0;
}
static_assert(check(0) == 0);

int main(int argc, char**) { return check(argc - 1); }
