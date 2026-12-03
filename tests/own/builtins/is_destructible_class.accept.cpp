// #218 [meta.unary.prop], [class.dtor], [except.spec]: __is_destructible,
// __is_nothrow_destructible and __is_trivially_destructible of class, union and enumeration
// operands, their arrays and references to them. Access is checked from a context unrelated to
// the class (is_destructible_friend_context.accept.cpp).
#define CHECK(T, destructible, nothrow, trivial)                                                     \
  static_assert(__is_destructible(T) == destructible);                                             \
  static_assert(__is_nothrow_destructible(T) == nothrow);                                          \
  static_assert(__is_trivially_destructible(T) == trivial);

struct Plain { int x; };
CHECK(Plain, true, true, true)
struct Provided { ~Provided() {} };
CHECK(Provided, true, true, false)
struct Defaulted { ~Defaulted() = default; };
CHECK(Defaulted, true, true, true)
struct Throwing { ~Throwing() noexcept(false) {} };
CHECK(Throwing, true, false, false)
struct DeclaredThrowing { ~DeclaredThrowing() noexcept(false); };
CHECK(DeclaredThrowing, true, false, false)
struct DeclaredNonthrowing { ~DeclaredNonthrowing() noexcept; };
CHECK(DeclaredNonthrowing, true, true, false)
struct Deleted { ~Deleted() = delete; };
CHECK(Deleted, false, false, false)
class Private { ~Private() {} };
CHECK(Private, false, false, false)
class PrivateDefaulted { ~PrivateDefaulted() = default; };
CHECK(PrivateDefaulted, false, false, false)
struct Protected { protected: ~Protected() = default; };
CHECK(Protected, false, false, false)
struct Virtual { virtual ~Virtual() = default; };
CHECK(Virtual, true, true, false)
struct VirtualThrowing { virtual ~VirtualThrowing() noexcept(false) {} };
CHECK(VirtualThrowing, true, false, false)
struct Abstract { virtual void f() = 0; };
CHECK(Abstract, true, true, true)

// The implicit destructor, or one defaulted without a specification, takes its subobjects'.
struct ThrowingMember { Throwing t; };
CHECK(ThrowingMember, true, false, false)
struct ThrowingBase : Throwing {};
CHECK(ThrowingBase, true, false, false)
struct ThrowingArrayMember { Throwing t[2]; };
CHECK(ThrowingArrayMember, true, false, false)
struct ThrowingMemberDefaulted { Throwing t; ~ThrowingMemberDefaulted() = default; };
CHECK(ThrowingMemberDefaulted, true, false, false)
struct ThrowingMemberNonthrowing { Throwing t; ~ThrowingMemberNonthrowing() noexcept {} };
CHECK(ThrowingMemberNonthrowing, true, true, false)
struct ProvidedMember { Provided p; };
CHECK(ProvidedMember, true, true, false)
struct Base { protected: ~Base() noexcept(false) {} };
struct DerivedFromProtected : Base {};
CHECK(DerivedFromProtected, true, false, false)
struct DerivedFromTrivialProtected : Protected {};
CHECK(DerivedFromTrivialProtected, true, true, true)
struct PrivateBase : private Provided {};
CHECK(PrivateBase, true, true, false)

// A deleted or inaccessible subobject destructor defines the implicit one as deleted ([class.dtor]/7).
struct DeletedMember { Deleted d; };
CHECK(DeletedMember, false, false, false)
struct PrivateMember { Private p; };
CHECK(PrivateMember, false, false, false)
struct DeletedBase : Deleted {};
CHECK(DeletedBase, false, false, false)

union Trivial { int a; float b; };
CHECK(Trivial, true, true, true)
union Manual { Provided p; int i; ~Manual() {} };
CHECK(Manual, true, true, false)
union ManualDefaulted { Provided p; int i; ~ManualDefaulted() = default; };
CHECK(ManualDefaulted, false, false, false)

CHECK(Plain[2], true, true, true)
CHECK(Throwing[2][3], true, false, false)
CHECK(Deleted[2], false, false, false)
CHECK(const Throwing, true, false, false)
CHECK(volatile Plain, true, true, true)
CHECK(Plain[], false, false, false)
CHECK(Throwing&, true, true, true)
CHECK(Deleted&&, true, true, true)
CHECK(Private&, true, true, true)

enum Unscoped { u };
enum class Scoped : char { s };
enum Opaque : int;
CHECK(Unscoped, true, true, true)
CHECK(Scoped, true, true, true)
CHECK(Opaque, true, true, true)
CHECK(Scoped[2], true, true, true)

// A lambda's closure type.
auto empty_closure = [] {};
CHECK(decltype(empty_closure), true, true, true)
auto capturing_closure = [p = Provided{}] {};
CHECK(decltype(capturing_closure), true, true, false)

// The specification in the complete-class context ([class.mem.general]).
struct Later { ~Later() noexcept(sizeof(Later) > 100) {} };
CHECK(Later, true, false, false)
struct Inside {
  int x;
  void f() { static_assert(__is_nothrow_destructible(Inside)); }
};

int main() {}
