// AAPCS64 argument passing as Linux has it: 8-byte stack slots, the even register pair of a
// 128-bit integer, records in registers, by reference and as homogeneous floating-point
// aggregates, and results of each kind.
struct Pair { long a, b; };
struct Small { char c; short s; };
struct Big { long a, b, c; };
struct Floats { float x, y, z; };
struct Doubles { double x, y; };

long stacked(long a, long b, long c, long d, long e, long f, long g, long h, char i, short j, int k, long l) {
  return a + b + c + d + e + f + g + h + i + j + k + l;
}
double floating(double a, float b, double c, float d, double e, float f, double g, float h, double i, float j) {
  return a + b + c + d + e + f + g + h + i + j;
}
long mixed(int a, double b, long c, float d, char e, double f) {
  return a + static_cast<long>(b) + c + static_cast<long>(d) + e + static_cast<long>(f);
}
__int128 wide(int a, __int128 b) { return b + a; }
__int128 wide_stacked(long a, long b, long c, long d, long e, long f, long g, __int128 h) {
  return h + a + b + c + d + e + f + g;
}
long pair(Pair p) { return p.a - p.b; }
Pair make_pair(long a, long b) { return {a, b}; }
int small(Small s) { return s.c + s.s; }
long big(Big b) { return b.a + b.b + b.c; }
Big make_big(long x) { return {x, x + 1, x + 2}; }
float floats(Floats f) { return f.x + f.y + f.z; }
Doubles make_doubles(double x) { return {x, x * 2}; }
long pairs_on_stack(Pair a, Pair b, Pair c, Pair d, Pair e) { return a.a + b.b + c.a + d.b + e.a + e.b; }

int main() {
  if (stacked(1, 2, 3, 4, 5, 6, 7, 8, 9, -10, 11, 12) != 58) return 1;
  if (floating(1, 2, 3, 4, 5, 6, 7, 8, 9.5, 10.5f) != 56) return 2;
  if (mixed(1, 2.5, 3, 4.5f, 5, 6) != 21) return 3;
  if (wide(-1, (__int128{3} << 64) + 1) != (__int128{3} << 64)) return 4;
  if (wide_stacked(1, 2, 3, 4, 5, 6, 7, __int128{1} << 70) != (__int128{1} << 70) + 28) return 5;
  if (pair({50, 8}) != 42) return 6;
  Pair p = make_pair(4, 5);
  if (p.a != 4 || p.b != 5) return 7;
  if (small({3, 400}) != 403) return 8;
  if (big({1, 2, 3}) != 6) return 9;
  Big b = make_big(10);
  if (b.a != 10 || b.c != 12) return 10;
  if (floats({0.5f, 1.5f, 2.0f}) != 4.0f) return 11;
  Doubles d = make_doubles(1.25);
  if (d.x != 1.25 || d.y != 2.5) return 12;
  if (pairs_on_stack({1, 2}, {3, 4}, {5, 6}, {7, 8}, {9, 10}) != 1 + 4 + 5 + 8 + 9 + 10) return 14;
  return 0;
}
