// [meta.unary.prop]: is_trivially_assignable<T, U> holds when the assignment is well-formed and
// calls no operation that is not trivial. [class.copy.assign]/9: a copy or move assignment
// operator is trivial when it is not user-provided and every base and member assignment it
// selects is trivial.
struct Trivial { int v; };
struct User { int v; User& operator=(const User& o) { v = o.v; return *this; } };
struct UserMove {
  int v;
  UserMove() = default;
  UserMove(const UserMove&) = default;
  UserMove& operator=(const UserMove&) = default;
  UserMove& operator=(UserMove&& o) noexcept { v = o.v; return *this; }
};
struct Defaulted { int v; Defaulted& operator=(const Defaulted&) = default; };
struct HoldsUser { User u; };
struct DerivesTrivial : Trivial { int w; };
struct FromInt { int v; FromInt& operator=(int x) { v = x; return *this; } };
struct Deleted { Deleted& operator=(const Deleted&) = delete; };
struct Converts { operator Trivial() const { return {}; } };
template <class T> struct Box { T value; };

static_assert(__is_trivially_assignable(Trivial&, const Trivial&));
static_assert(__is_trivially_assignable(Trivial&, Trivial&&));
static_assert(__is_trivially_assignable(Trivial&, Trivial));
static_assert(!__is_trivially_assignable(const Trivial&, const Trivial&));
static_assert(!__is_trivially_assignable(User&, const User&));
static_assert(!__is_trivially_assignable(User&, User&&));
static_assert(__is_trivially_assignable(UserMove&, const UserMove&));
static_assert(!__is_trivially_assignable(UserMove&, UserMove&&));
static_assert(__is_trivially_assignable(Defaulted&, const Defaulted&));
static_assert(!__is_trivially_assignable(HoldsUser&, const HoldsUser&));
static_assert(__is_trivially_assignable(DerivesTrivial&, const DerivesTrivial&));
static_assert(!__is_trivially_assignable(FromInt&, int));
static_assert(!__is_trivially_assignable(Deleted&, const Deleted&));
static_assert(!__is_trivially_assignable(Trivial&, const Converts&));
static_assert(__is_trivially_assignable(Box<int>&, const Box<int>&));
// The implicit operator of a class whose base or member assignment is user-provided (#360).
struct DerivesUser : User {};
static_assert(__is_assignable(DerivesUser&, const DerivesUser&));
static_assert(!__is_trivially_assignable(DerivesUser&, const DerivesUser&));
static_assert(__is_assignable(Box<User>&, const Box<User>&));
static_assert(!__is_trivially_assignable(Box<User>&, const Box<User>&));
// A member's defaulted operator is trivial; its user-provided move is selected by an rvalue
// ([class.copy.assign]/4, /9).
struct HoldsDefaulted { Defaulted d; };
static_assert(__is_trivially_assignable(HoldsDefaulted&, const HoldsDefaulted&));
static_assert(__is_trivially_assignable(HoldsDefaulted&, HoldsDefaulted&&));
struct HoldsUserMove { UserMove m; };
static_assert(__is_trivially_assignable(HoldsUserMove&, const HoldsUserMove&));
static_assert(!__is_trivially_assignable(HoldsUserMove&, HoldsUserMove&&));
// A member template's specialization is user-provided: a const object selects
// `operator=(const auto&) const`, as std::ignore's type does; a non-const one still selects the
// implicit copy assignment ([over.match.best], [class.copy.assign]/9).
struct Ignore { constexpr const Ignore& operator=(const auto&) const noexcept { return *this; } };
static_assert(__is_assignable(const Ignore&, const Ignore&));
static_assert(!__is_trivially_assignable(const Ignore&, const Ignore&));
static_assert(!__is_trivially_assignable(const Ignore&, int));
static_assert(__is_trivially_assignable(Ignore&, const Ignore&));

int main() { return 0; }
