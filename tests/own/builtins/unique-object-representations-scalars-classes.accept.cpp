// [meta.unary.prop], [basic.fundamental], [class.bit], [class.union] (#328): scalars and complete
// classes. Integers, `bool`, characters, enumerations, pointers and pointers to members have
// unique object representations; floating types and `nullptr_t` do not. A trivially copyable
// class has them when its subobjects do and their value bits fill it: no padding, no unnamed
// bits after a bit-field. A union has them when each member does and fills it. GCC 16.2 and
// Clang 23.1.5 agree on each of these. They differ on reference and empty `[[no_unique_address]]`
// members and a union's unnamed bit-field (docs/compatibility.toml,
// unique-object-representations-members). Unnamed and `bool` bit-fields wait for #307.
struct Empty {};
struct I { int a; };
struct II { int a, b; };
struct IC { int a; char c; };
struct CI { char c; int a; };
struct Bits { unsigned a : 16, b : 16; };
struct ShortBits { unsigned a : 3; };
struct MixedBits { unsigned a : 8; unsigned char b; unsigned short c; };
struct Virtual { virtual void f(); int a; };
struct Copying { int a; Copying(const Copying&); };
struct Derived : I { int b; };
struct EmptyBase : Empty { int a; };
struct TwoEmptyBases : Empty, I { int b; };
struct Float { float f; };
struct Pointer { int* p; long n; };
struct Shorts { short a, b; int c; };
struct alignas(8) Overaligned { int a; };
struct Nested { struct { int x; } in; int y; };
struct Chars { char c[3]; char d; };
struct Members { int I::* p; void (I::*f)(); };
struct Null { decltype(nullptr) n; };
struct EmptyMember { Empty e; int a; };
struct Anonymous { union { int x; unsigned y; }; int z; };
union Same { int a; unsigned b; };
union Unequal { int a; char c; };
union HasFloat { int a; float f; };
union NoMembers {};
union WithStruct { struct { int a; } s; unsigned b; };
enum Small : unsigned char {};
enum Plain {};
enum class Scoped : long {};

static_assert(__has_unique_object_representations(int));
static_assert(__has_unique_object_representations(bool));
static_assert(__has_unique_object_representations(wchar_t));
static_assert(__has_unique_object_representations(char16_t));
static_assert(__has_unique_object_representations(char32_t));
static_assert(__has_unique_object_representations(unsigned long long));
static_assert(__has_unique_object_representations(__uint128_t));
static_assert(__has_unique_object_representations(const volatile int));
static_assert(__has_unique_object_representations(int*));
static_assert(__has_unique_object_representations(void (*)()));
static_assert(__has_unique_object_representations(int I::*));
static_assert(__has_unique_object_representations(void (I::*)()));
static_assert(__has_unique_object_representations(Small));
static_assert(__has_unique_object_representations(Plain));
static_assert(__has_unique_object_representations(Scoped));
static_assert(__has_unique_object_representations(int[3]));
static_assert(__has_unique_object_representations(int[]));
static_assert(!__has_unique_object_representations(long double));
static_assert(!__has_unique_object_representations(decltype(nullptr)));

static_assert(__has_unique_object_representations(I));
static_assert(__has_unique_object_representations(volatile I));
static_assert(__has_unique_object_representations(II));
static_assert(__has_unique_object_representations(Bits));
static_assert(__has_unique_object_representations(MixedBits));
static_assert(__has_unique_object_representations(Derived));
static_assert(__has_unique_object_representations(EmptyBase));
static_assert(__has_unique_object_representations(TwoEmptyBases));
static_assert(__has_unique_object_representations(Pointer));
static_assert(__has_unique_object_representations(Shorts));
static_assert(__has_unique_object_representations(Nested));
static_assert(__has_unique_object_representations(Chars));
static_assert(__has_unique_object_representations(Members));
static_assert(__has_unique_object_representations(Same));
static_assert(__has_unique_object_representations(WithStruct));
static_assert(__has_unique_object_representations(I[2]));
static_assert(__has_unique_object_representations(Anonymous));

static_assert(!__has_unique_object_representations(Empty));
static_assert(!__has_unique_object_representations(Empty[2]));
static_assert(!__has_unique_object_representations(IC));
static_assert(!__has_unique_object_representations(CI));
static_assert(!__has_unique_object_representations(ShortBits));
static_assert(!__has_unique_object_representations(Virtual));
static_assert(!__has_unique_object_representations(Copying));
static_assert(!__has_unique_object_representations(Float));
static_assert(!__has_unique_object_representations(Overaligned));
static_assert(!__has_unique_object_representations(Null));
static_assert(!__has_unique_object_representations(EmptyMember));
static_assert(!__has_unique_object_representations(Unequal));
static_assert(!__has_unique_object_representations(HasFloat));
static_assert(!__has_unique_object_representations(NoMembers));

// The library trait in a template, as `<atomic>` asks it.
template <class T>
inline constexpr bool padded = !__has_unique_object_representations(T);
static_assert(!padded<int> && !padded<long> && !padded<bool> && !padded<int*> && padded<IC>);
int main() {}
