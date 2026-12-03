#include "shapes.hpp"

Copied make_copied(const char* p, unsigned long n) noexcept { return Copied(View{p, n}); }
unsigned long take_copied(Copied c, long z) noexcept { return c.v.n * 10 + unsigned(c.copies) + z * 100; }
Unmovable make_unmovable(const char* p, unsigned long n) noexcept { return Unmovable(View{p, n}); }
unsigned long take_unmovable(Unmovable u, long z) noexcept { return u.v.n * 10 + (unsigned long)(u.v.p[0] - 'a') + z * 100; }
HoldsCopied make_holds_copied(const char* p, int k) noexcept { return HoldsCopied{Copied(View{p, 2}), k}; }
long take_holds_copied(HoldsCopied h, long z) noexcept { return long(h.c.v.n) * 100 + h.c.copies * 10 + h.k + z * 1000; }
CopiedArray make_copied_array(const char* p) noexcept { return CopiedArray{{Copied(View{p, 1}), Copied(View{p + 1, 2})}}; }
long take_copied_array(CopiedArray a) noexcept {
  return long(a.c[0].v.n) * 1000 + long(a.c[1].v.n) * 100 + a.c[0].copies * 10 + a.c[1].copies + (a.c[1].v.p[0] - 'a');
}
FromCopied make_from_copied(const char* p, long k) noexcept { return FromCopied(View{p, 3}, k); }
long take_from_copied(FromCopied f) noexcept { return long(f.v.n) * 100 + f.copies * 10 + f.k; }
HoldsCounted make_holds_counted(int* destroyed, long k) noexcept { return HoldsCounted{Counted{View{"q", 1}, destroyed}, k}; }
long take_holds_counted(HoldsCounted h) noexcept { return *h.c.destroyed * 100 + h.k; }
HoldsMoveOnly make_holds_move_only(const char* p) noexcept { return HoldsMoveOnly{MoveOnly(View{p, 4})}; }
long take_holds_move_only(HoldsMoveOnly h) noexcept { return long(h.m.v.n) * 10 + h.m.moves; }
DefaultedCopied make_defaulted_copied(const char* p) noexcept { return DefaultedCopied(View{p, 5}); }
long take_defaulted_copied(DefaultedCopied d) noexcept { return long(d.c.v.n) * 10 + d.c.copies; }
HoldsSealed make_holds_sealed(const char* p) noexcept { return HoldsSealed{Sealed(View{p, 6})}; }
unsigned long take_holds_sealed(HoldsSealed h, long z) noexcept { return h.s.v.n * 10 + (unsigned long)(h.s.v.p[1] - 'a') + z * 100; }
Box<View> make_box(const char* p, unsigned long n) noexcept { return Box<View>(View{p, n}); }
unsigned long take_box(Box<View> b) noexcept { return b.t.n; }

Wrapped make_wrapped(const char* p, unsigned long n) noexcept { return Wrapped{View{p, n}}; }
unsigned long take_wrapped(Wrapped w, long z) noexcept { return w.v.n * 10 + (unsigned long)(w.v.p[0] - 'a') + z * 100; }
WrappedLong make_wrapped_long(const char* p, long k) noexcept { return WrappedLong{View{p, 7}, k}; }
long take_wrapped_long(WrappedLong w, long z) noexcept { return long(w.v.n) * 100 + w.k * 10 + z + (w.v.p[0] - 'a') * 1000; }
HoldsDefaulted make_holds_defaulted(const char* p, unsigned long n) noexcept { return HoldsDefaulted{Defaulted(View{p, n})}; }
unsigned long take_holds_defaulted(HoldsDefaulted h, long z) noexcept { return h.d.v.n * 10 + z * 100; }
Pair<View> make_pair(const char* p) noexcept { return Pair<View>{View{p, 1}, View{p + 1, 2}}; }
unsigned long take_pair(Pair<View> p, long z) noexcept {
  return p.a.n * 1000 + p.b.n * 100 + (unsigned long)(p.b.p[0] - 'a') * 10 + (unsigned long)z;
}
Tagged make_tagged(const char* p, unsigned long n) noexcept {
  Tagged t{};
  t.kind = 2;
  t.u.v = View{p, n};
  return t;
}
unsigned long take_tagged(Tagged t, long z) noexcept { return (unsigned long)t.kind * 1000 + t.u.v.n * 10 + (unsigned long)z; }
