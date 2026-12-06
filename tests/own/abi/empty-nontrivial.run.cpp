// #641: an empty class not trivial for calls passes by address and returns through the hidden
// result pointer, as a class with data does (Itanium C++ ABI §3.1.2.3, §3.1.3.1): across objects
// of this compiler and Clang, both ways, with an empty base too.
// PEER: empty-nontrivial-peer.cpp
// EXIT: 0
struct E {};
struct N {
  N() = default;
  N(const N&) {}
  ~N() {}
};
struct NB : E {
  ~NB() {}
};

int peer_n(int a, N, int b, NB, int c);
N peer_make_n(int);
NB peer_make_nb(int);
const void* peer_address(N n);
int peer_calls_main();

int main_n(int a, N, int b, NB, int c) { return a * 100 + b * 10 + c; }
N main_make_n(int) { return {}; }
NB main_make_nb(int) { return {}; }
const void* main_address(N n) { return &n; }

int main() {
  if (peer_n(1, N{}, 2, NB{}, 3) != 123) return 1;
  N n = peer_make_n(0);
  NB nb = peer_make_nb(0);
  (void)nb;
  // The parameter is a copy made by the caller, at a distinct address.
  if (peer_address(n) == &n) return 2;
  if (peer_calls_main() != 0) return 3;
  return 0;
}
