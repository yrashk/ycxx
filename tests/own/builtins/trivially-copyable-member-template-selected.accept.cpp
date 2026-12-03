// #2079: a member class's forwarding constructor template beats the copy constructor that the
// implicit move would fall back to ([over.match.best], [over.ics.rank]). A template's
// specialization is not a move constructor, so the move is not trivial ([class.copy.ctor]/11) and
// the class is not trivially copyable ([class.prop]/1). The same holds for an assignment template
// and the implicit move assignment ([class.copy.assign]/9), and for a mutable member's copy.
// XFAIL: gcc GCC 16 reports these classes trivially copyable until their moves are used; -fcompat=gcc follows it (docs/compatibility.toml, trivially-copyable-template-selection)
struct C { int v; C(const C&) = default; template <class T> C(T&&); };
struct W { C c; };
static_assert(!__is_trivially_copyable(W));
static_assert(!__is_trivially_copyable(W[2]));
struct Nested { W w; long k; };
static_assert(!__is_trivially_copyable(Nested));
struct Derived : C {};
static_assert(!__is_trivially_copyable(Derived));
struct Constant { const C c; };
static_assert(!__is_trivially_copyable(Constant));
struct Mutable { mutable C c; };
static_assert(!__is_trivially_copyable(Mutable));
struct Deleted { int v; Deleted(const Deleted&) = delete; template <class T> Deleted(T&&); };
struct WithDeleted { Deleted d; };
static_assert(!__is_trivially_copyable(WithDeleted));

struct A { int v; A& operator=(const A&) = default; template <class T> A& operator=(T&&); };
struct WithA { A a; };
static_assert(!__is_trivially_copyable(WithA));

// A template is no better than the copy, or is not viable: the copy is selected.
static_assert(__is_trivially_copyable(C));
struct Same { int v; Same(const Same&) = default; template <class T> Same(const T&); };
struct WithSame { Same s; };
static_assert(__is_trivially_copyable(WithSame));
struct Lvalue { int v; Lvalue(const Lvalue&) = default; template <class T> Lvalue(T&); };
struct WithLvalue { Lvalue l; };
static_assert(__is_trivially_copyable(WithLvalue));
struct Constrained { int v; Constrained(const Constrained&) = default; template <class T> requires (sizeof(T) > 64) Constrained(T&&); };
struct WithConstrained { Constrained c; };
static_assert(__is_trivially_copyable(WithConstrained));
struct Moves { int v; Moves(const Moves&) = default; Moves(Moves&&) = default; template <class T> Moves(T&&); };
struct WithMoves { Moves m; };
static_assert(__is_trivially_copyable(WithMoves));
