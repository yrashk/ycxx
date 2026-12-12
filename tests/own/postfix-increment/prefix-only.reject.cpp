// #3215: a class with only a prefix `operator++()` has no postfix candidate, and the built-in
// postfix operator needs an arithmetic or pointer operand ([over.inc]/1, [expr.post.incr]).
struct OnlyPrefix {
  OnlyPrefix& operator++() { return *this; }
};
void f(OnlyPrefix x) { x++; } //! error
