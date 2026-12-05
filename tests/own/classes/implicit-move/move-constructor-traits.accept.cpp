// The implicit move constructor's properties ([class.copy.ctor]/8, /11, [except.spec]/8, #244):
// it is not trivial when it calls a subobject's move, and its exception specification is that of
// the moves it calls, not of the copies.
struct D {
  D();
  D(D&&);
  D(const D&);
};
struct Member { D d; };
static_assert(__is_constructible(Member, Member&&));
static_assert(!__is_trivially_constructible(Member, Member&&));

struct Trivial { int x; };
static_assert(__is_trivially_constructible(Trivial, Trivial&&));

struct NothrowMove { NothrowMove(); NothrowMove(NothrowMove&&) noexcept; NothrowMove(const NothrowMove&); };
struct HoldsNothrow { NothrowMove n; };
static_assert(__is_nothrow_constructible(HoldsNothrow, HoldsNothrow&&));
static_assert(!__is_nothrow_constructible(HoldsNothrow, HoldsNothrow&));

struct ThrowingMove { ThrowingMove(); ThrowingMove(ThrowingMove&&); ThrowingMove(const ThrowingMove&) noexcept; };
struct HoldsThrowing { ThrowingMove m; };
static_assert(!__is_nothrow_constructible(HoldsThrowing, HoldsThrowing&&));
// The implicit copy's specification, non-throwing here, is #2078.

int main() {}
