// #1607: [class.mem.general]/7, [except.spec]:
// Earlier member's deferred noexcept(...) observing a later member's deferred noexcept(true).
// XFAIL: clang rejects forward reference to a later member's parenthesized noexcept before class end
struct S {
  void f() noexcept(noexcept(g())) {}
  static void g() noexcept(true) {}
};
static_assert(noexcept(S{}.f()));
