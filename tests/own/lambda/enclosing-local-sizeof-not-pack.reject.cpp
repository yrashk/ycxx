// `sizeof...` in a lambda names an enclosing local that is not a pack ([expr.sizeof]/5).
template<class... Args> unsigned long f(Args... args) {
  int x = 0;
  return [&] { return sizeof...(x); }(); //! error
}
int main() { return int(f(1)); }
