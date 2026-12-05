// #307, [class.bit]/2: unnamed bit-fields among the declarators of one member-declaration.
// EXIT: 0
struct K { int a : 3, : 5, b : 8, : 0; char c; unsigned : 4, d : 4; };
static_assert(sizeof(K) == 8 && __builtin_offsetof(K, c) == 4);
struct M { mutable int : 3; int x; };  // as GCC and Clang accept it
static_assert(sizeof(M) == 8 && __builtin_offsetof(M, x) == 4);
int main() {
  K k{1, 2, 'c', 3};
  if (k.a != 1 || k.b != 2 || k.c != 'c' || k.d != 3) return 1;
  k.d = 15;
  k.a = -1;
  if (k.d != 15 || k.a != -1 || k.b != 2) return 2;
  return M{4}.x == 4 ? 0 : 3;
}
