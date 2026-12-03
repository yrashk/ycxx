// [meta.unary.prop]: implicit special members are nothrow; a throwing destructor makes the
// variable definition potentially throwing, as Clang and GCC count it.
struct Record {};
struct ThrowingDestructor { ~ThrowingDestructor() noexcept(false); };
static_assert(__is_nothrow_constructible(Record));
static_assert(__is_nothrow_constructible(Record, const Record&));
static_assert(__is_nothrow_constructible(Record, Record&&));
static_assert(__is_constructible(ThrowingDestructor));
static_assert(!__is_nothrow_constructible(ThrowingDestructor));
