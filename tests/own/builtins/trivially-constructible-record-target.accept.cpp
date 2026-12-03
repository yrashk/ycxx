// [meta.unary.prop], [class.default.ctor], [class.copy.ctor], [class.dtor]: trivial when every
// operation the variable definition calls is, its destructor included.
struct Record {};
struct UserDefault { UserDefault(); };
struct UserCopy { UserCopy() = default; UserCopy(const UserCopy&); };
struct UserDestructor { ~UserDestructor(); };
struct Polymorphic { virtual void f(); };
static_assert(__is_trivially_constructible(Record));
static_assert(__is_trivially_constructible(Record, const Record&));
static_assert(__is_trivially_constructible(Record, Record&&));
static_assert(!__is_trivially_constructible(UserDefault));
static_assert(__is_trivially_constructible(UserDefault, const UserDefault&));
static_assert(__is_trivially_constructible(UserCopy));
static_assert(!__is_trivially_constructible(UserCopy, const UserCopy&));
static_assert(!__is_trivially_constructible(UserDestructor));
static_assert(!__is_trivially_constructible(UserDestructor, const UserDestructor&));
static_assert(!__is_trivially_constructible(Polymorphic));
static_assert(!__is_trivially_constructible(Polymorphic, const Polymorphic&));
