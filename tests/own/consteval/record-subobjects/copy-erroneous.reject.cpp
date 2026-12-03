// [basic.indet], [class.copy.ctor], [expr.const]: the implicit copy constructor copies each
// member, and copying a member that holds an erroneous value is erroneous behavior, which a
// constant expression cannot have. A whole-result copy, as a function's return does, needs every
// member initialized.
// XFAIL: gcc GCC 16.2 copies the erroneous member (docs/compatibility.toml, trivial-copy-erroneous-member, #2067).
struct Output { int values[4]; int count = 0; };
struct Result { int status = 0; Output output; };
constexpr Result make() { Result r; r.output.values[0] = 42; r.output.count = 1; return r; }
static_assert(make().output.values[0] == 42); //! error
constexpr int by_copy() { Result r; r.output.values[0] = 7; Result c = r; return c.output.values[0]; }
static_assert(by_copy() == 7); //! error

int main() {}
