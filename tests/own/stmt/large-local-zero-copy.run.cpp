// Large local byte arrays and trivial byte-aligned struct copies lower via compact loops
// rather than unrolling scalar loads/stores per byte ([dcl.init.general], [class.copy.ctor]).
// EXIT: 0

struct Empty {};

template <unsigned N>
struct ByteStruct {
  unsigned char b[N];
};

static ByteStruct<65> g_src65{{4, 5, 6}};
static ByteStruct<65> g_dst65;
static ByteStruct<10500> g_src10500{{1, 2, 3}};
static ByteStruct<10500> g_dst10500;
static ByteStruct<20000> g_src20000{{9, 8, 7}};
static ByteStruct<20000> g_dst20000;

template <unsigned N>
static int check_arr_zero() {
  unsigned char buf[N] = {};
  if (buf[0] != 0 || buf[N - 1] != 0) return -1;
  buf[0] = 3;
  buf[N - 1] = 7;
  return N == 1 ? (buf[0] == 7 ? 10 : -2) : (buf[0] + buf[N - 1]);
}

template <unsigned N>
static int check_arr_erroneous() {
  unsigned char buf[N];
  buf[0] = 1;
  buf[N - 1] = 2;
  return buf[0] + buf[N - 1];
}

static int check_volatile_20k() {
  volatile unsigned char buf[20000];
  buf[0] = 5;
  buf[19999] = 6;
  return buf[0] + buf[19999];
}

static int check_aligned_64k() {
  alignas(16) volatile unsigned char buf[65536];
  buf[0] = 11;
  buf[65535] = 22;
  return buf[0] + buf[65535];
}

static ByteStruct<65> make_struct65() {
  ByteStruct<65> s{};
  s.b[0] = 10;
  s.b[64] = 20;
  return s;
}

int main() {
  Empty e1{}, e2{};
  e2 = e1;
  if (check_arr_zero<1>() != 10) return 1;
  if (check_arr_zero<7>() != 10) return 2;
  if (check_arr_zero<16>() != 10) return 3;
  if (check_arr_zero<17>() != 10) return 4;
  if (check_arr_zero<63>() != 10) return 5;
  if (check_arr_zero<64>() != 10) return 6;
  if (check_arr_zero<65>() != 10) return 7;
  if (check_arr_erroneous<16665>() != 3) return 8;
  if (check_arr_zero<20000>() != 10) return 9;
  if (check_arr_zero<65536>() != 10) return 10;
  if (check_volatile_20k() != 11) return 11;
  if (check_aligned_64k() != 33) return 12;

  g_src65.b[64] = 99;
  g_dst65 = g_src65;
  if (g_dst65.b[0] != 4 || g_dst65.b[64] != 99) return 13;

  g_src10500.b[10499] = 42;
  g_dst10500 = g_src10500;
  g_dst10500 = g_dst10500;
  if (g_dst10500.b[0] != 1 || g_dst10500.b[2] != 3 || g_dst10500.b[10499] != 42) return 14;

  g_src20000.b[19999] = 77;
  g_dst20000 = g_src20000;
  if (g_dst20000.b[0] != 9 || g_dst20000.b[19999] != 77) return 15;

  ByteStruct<65> r = make_struct65();
  if (r.b[0] != 10 || r.b[64] != 20) return 16;
  return 0;
}
