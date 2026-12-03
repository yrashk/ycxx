// #1934: the special members of a class with class-valued subobjects select its members' and
// bases' operations ([class.prop], [class.copy.ctor]/10-11, [class.copy.assign]/7-9, [class.dtor]).
struct Plain { const char* p; unsigned long n; };
struct Copied { int v; Copied(const Copied&); };
struct Moved { int v; Moved(Moved&&); };
struct Destroyed { int v; ~Destroyed(); };
struct NoCopy { int v; NoCopy(const NoCopy&) = delete; };  // its copy assignment stays trivial
struct Defaulted { Plain p; Defaulted(const Defaulted&) = default; Defaulted& operator=(const Defaulted&) = default; };
struct Polymorphic { virtual void f(); };
class Hidden { ~Hidden(); };

struct HoldsPlain { Plain p; int k; };
static_assert(__is_trivially_copyable(HoldsPlain));
struct HoldsPlainArray { Plain p[2][3]; };
static_assert(__is_trivially_copyable(HoldsPlainArray));
struct HoldsCopied { Copied c; };
static_assert(!__is_trivially_copyable(HoldsCopied));
struct HoldsCopiedArray { Copied c[2]; };
static_assert(!__is_trivially_copyable(HoldsCopiedArray));
struct HoldsMoved { Moved m; };
static_assert(!__is_trivially_copyable(HoldsMoved));
struct HoldsDestroyed { Destroyed d; };
static_assert(!__is_trivially_copyable(HoldsDestroyed));
// Its copy and move constructors are deleted, its copy assignment trivial.
struct HoldsNoCopy { NoCopy c; };
static_assert(__is_trivially_copyable(HoldsNoCopy));
struct HoldsDefaulted { Defaulted d; };
static_assert(__is_trivially_copyable(HoldsDefaulted));
struct HoldsPolymorphic { Polymorphic p; };
static_assert(!__is_trivially_copyable(HoldsPolymorphic));
// A deleted destructor is not trivial and non-deleted.
struct HoldsHidden { Hidden h; };
static_assert(!__is_trivially_copyable(HoldsHidden));

struct FromPlain : Plain { int k; };
static_assert(__is_trivially_copyable(FromPlain));
struct FromCopied : Copied { int k; };
static_assert(!__is_trivially_copyable(FromCopied));
struct FromDestroyed : Destroyed {};
static_assert(!__is_trivially_copyable(FromDestroyed));
struct FromPolymorphic : Polymorphic {};
static_assert(!__is_trivially_copyable(FromPolymorphic));
struct Virtual : virtual Plain {};
static_assert(!__is_trivially_copyable(Virtual));

// A defaulted operation is nontrivial when a member's is.
struct DefaultedCopied { Copied c; DefaultedCopied(const DefaultedCopied&) = default; };
static_assert(!__is_trivially_copyable(DefaultedCopied));
// A user-provided operation of its own.
struct OwnCopy { Plain p; OwnCopy(const OwnCopy&); };
static_assert(!__is_trivially_copyable(OwnCopy));
struct OwnDestructor { Plain p; ~OwnDestructor(); };
static_assert(!__is_trivially_copyable(OwnDestructor));
struct DefaultedVirtualDestructor { Plain p; virtual ~DefaultedVirtualDestructor() = default; };
static_assert(!__is_trivially_copyable(DefaultedVirtualDestructor));

union Variant { Plain p; long x; };
static_assert(__is_trivially_copyable(Variant));
struct Tagged { int kind; union { Plain p; long x; } u; };
static_assert(__is_trivially_copyable(Tagged));

template <class T> struct Box { T t; };
static_assert(__is_trivially_copyable(Box<Plain>));
static_assert(!__is_trivially_copyable(Box<Copied>));
static_assert(__is_trivially_copyable(Box<Box<Plain>>));
