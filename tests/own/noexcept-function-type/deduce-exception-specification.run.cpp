template<bool Nonthrowing>
int call(int (*callback)() noexcept(Nonthrowing)) {
  return callback() + (Nonthrowing ? 100 : 200);
}

int throwing() { return 3; }
int nonthrowing() noexcept { return 5; }

int main() {
  if (call(throwing) != 203) return 1;
  if (call(nonthrowing) != 105) return 2;
  if (call<false>(nonthrowing) != 205) return 3;
  return 0;
}
