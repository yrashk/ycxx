// XFAIL: gcc GCC 16.2 considers the conversion to int ambiguous (#2714).
// Under [dcl.init.ref]/5.3.2, binding an rvalue reference selects the reference-compatible rvalue.
struct Both { operator int&(); operator int(); };
int&& selected = Both{};
