// #2474: with user-defined conversions for list-initialization's constructor arguments, `{1, 2}`
// converts to Box by its constructor template as to Other, so the call is ambiguous
// ([over.ics.list]/7, [over.match.best]); copy-list-initialization still rejects an explicit
// winner ([over.match.list]/1).
struct A { int v; A(int x) : v(x) {} };
struct Box { int v; template <class T> Box(T t, A a) : v(int(t) + a.v) {} };
struct Other { int v; Other(int, int) : v(0) {} };
struct Explicit { int v; explicit Explicit(int t, A a) : v(t + a.v) {} };
int pick(Box) { return 1; }
int pick(Other) { return 2; }
int amb() { return pick({1, 2}); } //! error
Explicit no() { Explicit e = {1, 2}; return e; } //! error
