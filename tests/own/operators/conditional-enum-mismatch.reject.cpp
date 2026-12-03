// #1833: [expr.cond]/7.2 applies the usual arithmetic conversions, which do not mix two different
// enumerations or an enumeration and a floating type ([expr.arith.conv]/1.2, P2864), nor a scoped
// enumeration and an integer (/1.1).
enum E { a };
enum F { b };
enum class S { s };
int f(bool c) { return c ? a : b; } //! error
double g(bool c) { return c ? a : 1.0; } //! error
int h(bool c) { return c ? S::s : 0; } //! error
int main() { return f(true) + int(g(false)) + h(true); }
