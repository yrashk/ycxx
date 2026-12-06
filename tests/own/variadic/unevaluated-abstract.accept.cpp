// [expr.call]/12, [expr.context]/1, [class.abstract]/3: an abstract class argument that the
// ellipsis matches in an unevaluated operand creates no object, so `sizeof`, `noexcept`,
// `decltype`, SFINAE on a `decltype` return type and a requires-expression all accept it
// (#2821). GCC 16 and Clang 23 accept every case. unevaluated-abstract.reject.cpp checks a
// potentially-evaluated pass.
template <class T> T&& declval() noexcept;

struct Abs { virtual void f() = 0; };
struct AbsData { virtual void f() = 0; int x = 0; };

char test(...);
long test2(int);
char test2(...);

static_assert(sizeof(test(declval<Abs&>())) == 1);
static_assert(sizeof(test(declval<Abs>())) == 1);
static_assert(sizeof(test(declval<AbsData&>())) == 1);
static_assert(sizeof(test2(declval<Abs&>())) == 1);
static_assert(!noexcept(test(declval<Abs&>())));
using Result = decltype(test(declval<Abs&>()));
static_assert(sizeof(Result) == 1);

template <class T> auto has(int) -> decltype(test(declval<T&>()), long{});
template <class T> char has(...);
static_assert(sizeof(has<Abs>(0)) == sizeof(long));
static_assert(sizeof(has<AbsData>(0)) == sizeof(long));

template <class T> concept Passes = requires(T& t) { test(t); };
static_assert(Passes<Abs> && Passes<AbsData>);
