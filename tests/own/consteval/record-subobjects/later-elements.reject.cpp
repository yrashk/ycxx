// [dcl.init.aggr], [basic.life], [expr.const]: an element initializer cannot read a later
// element, whose initialization has not begun (#2066).
// XFAIL: gcc GCC 16.2 reads the later element's value (docs/compatibility.toml, later-element-read, #2067).
struct Text { const char* data; int size; };
constexpr int later() {
  Text t[2] = {{"a", t[1].size}, {"bc", 2}};
  return t[0].size;
}
static_assert(later() == 2); //! error

// A member function that reads a field of an element whose initialization is pending.
struct C {
  int v;
  constexpr int twice() const { return v * 2; }
};
constexpr int self() {
  C cs[2] = {{1}, {cs[1].twice()}};
  return cs[1].v;
}
static_assert(self() == 2); //! error

int main() {}
