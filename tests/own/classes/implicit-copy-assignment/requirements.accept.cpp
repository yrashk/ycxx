// What a requires-expression sees of the implicit copy and move assignment (#360): the operator
// exists where every base's and member's assignment is selected, and is deleted otherwise
// ([class.copy.assign]/10); a deleted implicit move is no candidate ([over.match.funcs.general]/8).
template <class T> concept CopyAssignable = requires(T& a, const T& b) { a = b; };
template <class T> concept MoveAssignable = requires(T& a, T&& b) { a = static_cast<T&&>(b); };

struct U {
  int a;
  U() = default;
  U(const U&) = default;
  U& operator=(const U&);
};
U& U::operator=(const U&) = default;
struct X : U {};
static_assert(CopyAssignable<X> && MoveAssignable<X>);

struct MoveOnly {
  MoveOnly() = default;
  MoveOnly(MoveOnly&&) = default;
  MoveOnly& operator=(MoveOnly&&) { return *this; }
};
struct HoldsMoveOnly { MoveOnly m; };
static_assert(MoveAssignable<HoldsMoveOnly> && !CopyAssignable<HoldsMoveOnly>);
static_assert(__is_assignable(HoldsMoveOnly&, HoldsMoveOnly&&));
static_assert(!__is_assignable(HoldsMoveOnly&, const HoldsMoveOnly&));

struct User {
  int v = 0;
  User& operator=(const User&) { return *this; }
};
union Variant {
  User u;
  int i;
  Variant() : i(0) {}
};
static_assert(!CopyAssignable<Variant>);

class Private {
  Private& operator=(const Private&) = default;
public:
  Private() = default;
};
struct DerivesPrivate : Private {};
static_assert(!CopyAssignable<DerivesPrivate> && !MoveAssignable<DerivesPrivate>);

struct ConstMember : User { const int k = 0; };
static_assert(!CopyAssignable<ConstMember>);

int main() {}
