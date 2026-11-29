// #1598: [over.over]/1, [dcl.type.decltype]/1, [temp.arg.explicit]/4:
// decltype of a function template-id naming a unique specialization resolves its function type,
// preserves lvalue reference under parentheses, and does not odr-use / instantiate its body.

template <class T>
long single(T);

static_assert(__is_same(decltype(single<char>), long(char)));
static_assert(__is_same(decltype((single<char>)), long (&)(char)));
static_assert(__is_same(decltype(&single<char>), long (*)(char)));
static_assert(__is_same(decltype(&(single<char>)), long (*)(char)));

// Unevaluated decltype must not instantiate the body of the selected specialization.
template <class T>
long uninstantiated(T x) {
  return x.missing;
}
static_assert(__is_same(decltype(uninstantiated<int>), long(int)));

// Second template fails deduction (arity mismatch): unique match.
template <class T>
long arity(T);
template <class T, class U>
int arity(T, U);
static_assert(__is_same(decltype(arity<char>), long(char)));

// Second template fails its requires-clause: unique match.
template <class T>
  requires(sizeof(T) > 1)
long gated(T);
template <class T>
int gated(T);
static_assert(__is_same(decltype(gated<char>), int(char)));

// Non-template overload is ignored when explicit template arguments are given.
void mixed(int);
template <class T>
int mixed(T);
static_assert(__is_same(decltype(mixed<char>), int(char)));

// Static member function template-id.
struct S {
  template <class T>
  static long sm(T);
  template <class T, class U>
  static int sm(T, U);
};
static_assert(__is_same(decltype(S::sm<char>), long(char)));
static_assert(__is_same(decltype((S::sm<char>)), long (&)(char)));
static_assert(__is_same(decltype(&S::sm<char>), long (*)(char)));

// Deduced return type and conditional noexcept.
template <class T>
auto deduced(T x) {
  return x;
}
static_assert(__is_same(decltype(deduced<char>), char(char)));

template <class T>
void nothrow_fn(T) noexcept(sizeof(T) == 1);
static_assert(__is_same(decltype(nothrow_fn<char>), void(char) noexcept));
static_assert(__is_same(decltype(nothrow_fn<int>), void(int)));

// Requires expressions: ambiguous template-id fails satisfaction; unique one succeeds.
template <class T>
long ambig(T);
template <class T>
int ambig(T);

template <class T>
concept CanNameAmbig = requires { ambig<T>; };
template <class T>
concept CanNameSingle = requires { single<T>; };
template <class T>
concept CanNameGated = requires {
  { gated<T> };
};
static_assert(!CanNameAmbig<char>);
static_assert(CanNameSingle<char>);
static_assert(CanNameGated<char>);
