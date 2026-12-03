// [expr.const], [class.copy.ctor]: the implicit copy constructor reads each member, and a mutable
// member of a constant whose lifetime began outside the evaluation cannot be read (#2033).
// XFAIL: gcc GCC 16.2 copies the mutable member (docs/compatibility.toml, trivial-copy-mutable-member, #2067).
struct Counter { mutable int hits; int id; };
struct Wrapper { Counter c; };
constexpr Wrapper stored{{0, 1}};
constexpr Counter whole{0, 1};
constexpr int id_of(Counter c) { return c.id; }
constexpr int from_whole = id_of(whole);       //! error
constexpr int from_member = id_of(stored.c);   //! error
