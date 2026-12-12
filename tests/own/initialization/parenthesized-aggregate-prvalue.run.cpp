// [expr.type.conv], [dcl.init.general]: parenthesized direct-initialization of an aggregate prvalue.
struct Single { int value; };
struct Pair { int first, second; };
struct Query {};
struct Marker {};

template<class Q, class V>
struct Property {
  [[no_unique_address]] Q query;
  V value;
  [[no_unique_address]] const Marker marker{};
};
template<class Q, class V> Property(Q, V) -> Property<Q, V>;

constexpr int total(Pair pair) { return pair.first + pair.second; }
static_assert(total(Pair(9, 33)) == 42);

int main() {
  int next = 40;
  Pair ordered = Pair(++next, ++next);
  auto prop = Property(Query{}, 42);
  return Single(42).value != 42 || ordered.first != 41 || ordered.second != 42 || prop.value != 42;
}
