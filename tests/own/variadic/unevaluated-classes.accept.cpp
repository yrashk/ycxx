// [expr.call]/12, [expr.context]/1: a class argument the ellipsis matches in an unevaluated
// operand copies nothing, so a class whose copy is deleted or nontrivial still selects the
// `...` overload, and trait detection by `decltype` keeps the candidate (#641, #2813). GCC 16
// and Clang 23 accept every case. An abstract class there is #2821.
template <class T> T&& declval() noexcept;

struct NC { NC() = default; NC(const NC&) = delete; int x = 1; };
struct NT { NT() = default; NT(const NT&) {} ~NT() {} int x = 2; };
struct MoveOnly { MoveOnly() = default; MoveOnly(MoveOnly&&) = default; };
struct E {};

char test(...);
long test2(int);
char test2(...);

static_assert(sizeof(test(declval<NC>())) == 1);
static_assert(sizeof(test(declval<NC&>())) == 1);
static_assert(sizeof(test(declval<NT>())) == 1);
static_assert(sizeof(test(declval<NT&>())) == 1);
static_assert(sizeof(test(declval<MoveOnly&>())) == 1);
static_assert(sizeof(test(declval<E&>())) == 1);
static_assert(sizeof(test2(declval<NC&>())) == 1);
static_assert(noexcept(test(declval<NC&>())) == false);

template <class T> auto has(int) -> decltype(test(declval<T&>()), long{});
template <class T> char has(...);
static_assert(sizeof(has<NC>(0)) == sizeof(long));
static_assert(sizeof(has<NT>(0)) == sizeof(long));
static_assert(sizeof(has<MoveOnly>(0)) == sizeof(long));

template <class T> concept Passes = requires(T& t) { test(t); };
static_assert(Passes<NC> && Passes<NT> && Passes<MoveOnly> && Passes<E>);
