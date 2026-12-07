// [temp.dep.candidate]: a dependent call in an alias uses ADL at instantiation.
template<class T> T&& declval();
void pick() = delete;

template<class T>
using Alias = decltype(pick(declval<T>()));

template<class T>
concept HasPick = requires(T&& value) { pick(static_cast<T&&>(value)); };
template<class> struct Result;
template<class T> requires HasPick<T>
struct Result<T> {
  using type = decltype(pick(declval<T>()));
};

namespace lookup { struct Fixed {}; }
struct FixedResult {};
FixedResult fixed(...);
template<class T> struct Pair {};
template<class T> using Mixed = Pair<decltype(fixed(lookup::Fixed{})) (*)(Alias<T>)>;
template<class T> struct MemberMixed {
  using type = Pair<decltype(fixed(lookup::Fixed{})) (*)(Alias<T>)>;
};

namespace lookup {
struct Value {};
int pick(Value);
double fixed(Fixed);
}

static_assert(__is_same(Alias<lookup::Value>, int));
static_assert(__is_same(Result<lookup::Value>::type, int));
static_assert(__is_same(Mixed<lookup::Value>, Pair<FixedResult (*)(int)>));
static_assert(__is_same(MemberMixed<lookup::Value>::type, Pair<FixedResult (*)(int)>));
