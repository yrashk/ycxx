// [temp.dep.expr], [expr.prim.lambda.closure]: in a generic lambda, a member template call whose
// explicit template argument depends on the lambda's own template parameters waits for the
// call operator's specialization, also when the enclosing function is not a template.
template<unsigned... I> struct Indices {};
template<unsigned I> struct Constant { static constexpr unsigned value = I; };

struct Product {
  template<unsigned I> constexpr int get() const {
    static_assert(I < 3);
    return int(I) + 1;
  }
};

constexpr int sum(auto... values) { return (0 + ... + values); }

int explicit_parameter(const Product& p) {
  return [&]<unsigned I>() { return p.template get<I + 1>(); }.template operator()<1>();
}
int empty_pack(const Product& p) {
  return [&]<unsigned... I>(Indices<I...>) { return sum(p.get<0>(), p.template get<I + 1>()...); }(Indices<>{});
}
int nonempty_pack(const Product& p) {
  return [&]<unsigned... I>(Indices<I...>) { return sum(p.get<0>(), p.template get<I + 1>()...); }(Indices<0, 1>{});
}
int auto_parameter(const Product& p) {
  return [&](auto c) { return p.template get<decltype(c)::value + 1>(); }(Constant<0>{});
}

int main() {
  if (explicit_parameter(Product{}) != 3) return 1;
  if (empty_pack(Product{}) != 1) return 2;
  if (nonempty_pack(Product{}) != 1 + 2 + 3) return 3;
  if (auto_parameter(Product{}) != 2) return 4;
}
