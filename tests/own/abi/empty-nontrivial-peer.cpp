// The other side of empty-nontrivial.run.cpp, compiled by Clang.
struct E {};
struct N {
  N() = default;
  N(const N&) {}
  ~N() {}
};
struct NB : E {
  ~NB() {}
};

int peer_n(int a, N, int b, NB, int c) { return a * 100 + b * 10 + c; }
N peer_make_n(int) { return {}; }
NB peer_make_nb(int) { return {}; }
const void* peer_address(N n) { return &n; }

int main_n(int a, N, int b, NB, int c);
N main_make_n(int);
NB main_make_nb(int);
const void* main_address(N n);

// The calls in the other direction: this object calls the main object's definitions.
int peer_calls_main() {
  if (main_n(1, N{}, 2, NB{}, 3) != 123) return 1;
  N n = main_make_n(0);
  NB nb = main_make_nb(0);
  (void)nb;
  if (main_address(n) == &n) return 2;
  return 0;
}
