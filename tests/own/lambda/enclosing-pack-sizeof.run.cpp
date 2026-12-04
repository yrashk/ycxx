// `sizeof...` of the enclosing function template's parameter pack in a lambda's body: the name is
// a local of the enclosing function, kept in that function's table while the lambda's body is
// analysed. ycxx crashed looking it up in the lambda's own table ([expr.sizeof]/5,
// [expr.prim.lambda.capture], [temp.variadic]). Reduced from the <vector> work on #468.
// STDOUT: 2 0 3 3 5 2 2 23 2
extern "C" int printf(const char*, ...);
using size_t = decltype(sizeof 0);

template<class... Args> size_t by_ref(Args... args) { return [&] { return sizeof...(args); }(); }
template<class... Args> size_t by_copy(Args... args) { return [=] { return sizeof...(args); }(); }
template<class... Args> size_t captureless(Args... args) { return [] { return sizeof...(args); }(); }
template<class... Args> size_t nested(Args... args) { return [&] { return [&] { return sizeof...(args); }(); }(); }
template<class... Args> size_t with_fold(Args... args) { return [=] { return sizeof...(args) + (args + ... + 0); }(); }
template<class... Args> size_t pack_capture(Args... args) { return [&args...] { return sizeof...(args); }(); }
template<class... Args> size_t type_pack(Args...) { return [] { return sizeof...(Args); }(); }
template<class... Args> size_t generic_own(Args...) {
  return [](auto... ys) { return sizeof...(ys) * 10 + sizeof...(Args); }(1, 2);
}

int main() {
  auto generic_nested = [](auto... ys) { return [&] { return sizeof...(ys); }(); };
  printf("%zu %zu %zu %zu %zu %zu %zu %zu %zu\n", by_ref(1, 2), by_copy(), captureless('a', 'b', 'c'), nested(1, 2, 3),
         with_fold(1, 2), pack_capture(1, 2), type_pack(1, 2), generic_own('a', 'b', 'c'), generic_nested(1, 2));
  return 0;
}
