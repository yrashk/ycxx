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

// Constrained single static member function.
template <bool B>
struct CS {
  static void sf()
    requires B;
};
static_assert(__is_same(decltype(CS<true>::sf), void()));
static_assert(__is_same(decltype(&CS<true>::sf), void (*)()));

// Comma expression with resolved template-id.
static_assert(__is_same(decltype(0, single<char>), long (&)(char)));
static_assert(__is_same(decltype(0, S::sm<char>), long (&)(char)));

// Placeholder deduction for static member function template-id and constrained static member.
auto static_ptr = &S::sm<char>;
static_assert(__is_same(decltype(static_ptr), long (*)(char)));
decltype(auto) cs_ref = (CS<true>::sf);
static_assert(__is_same(decltype(cs_ref), void (&)()));

// Conditional with throw arm ([expr.cond]/2).
static_assert(__is_same(decltype(true ? single<char> : throw 0), long (&)(char)));
static_assert(__is_same(decltype(true ? throw 0 : S::sm<char>), long (&)(char)));

// Requires expressions: ambiguous, constraint-failing, and deleted template-ids fail satisfaction
// in simple requirements, compound requirements without `->`, and compound requirements with `->`.
template <class T>
long ambig(T);
template <class T>
int ambig(T);

template <class T>
  requires(sizeof(T) > 1)
long only_gated(T);

template <class T>
void del_tmpl(T) = delete;

template <class T>
concept Any = true;

template <class T>
concept CanNameAmbig = requires { ambig<T>; };
template <class T>
concept CanCompoundAmbig = requires {
  { ambig<T> };
};
template <class T>
concept CanCompoundNoexceptAmbig = requires {
  { ambig<T> } noexcept;
};
template <class T>
concept CanCompoundGated = requires {
  { only_gated<T> };
};
template <class T>
concept CanCompoundDel = requires {
  { del_tmpl<T> };
};
template <class T>
concept CanNameSingle = requires { single<T>; };
template <class T>
concept CanCompoundSingle = requires {
  { single<T> };
};
template <class T>
concept CanCompoundCommaStatic = requires {
  { 0, S::sm<T> } -> Any;
};
template <class T>
concept CanSimpleCommaAmbig = requires { 0, ambig<T>; };
template <class T>
concept CanCondThrowAmbig = requires {
  { true ? ambig<T> : throw 0 };
};
template <class T>
concept CanCondThrowStatic = requires {
  { true ? S::sm<T> : throw 0 } -> Any;
};

static_assert(!CanNameAmbig<char>);
static_assert(!CanCompoundAmbig<char>);
static_assert(!CanCompoundNoexceptAmbig<char>);
static_assert(!CanCompoundGated<char>);
static_assert(CanCompoundGated<int>);
static_assert(!CanCompoundDel<char>);
static_assert(CanNameSingle<char>);
static_assert(CanCompoundSingle<char>);
static_assert(CanCompoundCommaStatic<char>);
static_assert(!CanSimpleCommaAmbig<char>);
static_assert(!CanCondThrowAmbig<char>);
static_assert(CanCondThrowStatic<char>);
