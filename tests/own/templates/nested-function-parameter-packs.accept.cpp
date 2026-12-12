// [temp.variadic]: expand parameters within a function type used as a base argument.
template<class T> struct Holder { using type = T; };

template<class... Args> struct Function : Holder<void(Args...)> {};
static_assert(__is_same(Function<>::type, void()));
static_assert(__is_same(Function<int, long>::type, void(int, long)));

struct Object {};
template<class... Args> struct Method : Holder<int (Object::*)(Args...) const noexcept> {};
static_assert(__is_same(Method<double>::type, int (Object::*)(double) const noexcept));

template<class, class...> struct Base {};
template<class> struct Wrapper;
template<class Result, class... Args>
struct Wrapper<Result(Args...)> : Base<Wrapper<Result(Args...)>, Args...> {};
static_assert(__is_base_of(Base<Wrapper<int()>>, Wrapper<int()>));
static_assert(__is_base_of(Base<Wrapper<int(char, long)>, char, long>, Wrapper<int(char, long)>));

// In the absence of an inner expansion, the parameter type belongs to the base expansion.
template<class... Args> struct Bases : Holder<void(Args)>... {};
static_assert(__is_base_of(Holder<void(int)>, Bases<int, long>));
static_assert(__is_base_of(Holder<void(long)>, Bases<int, long>));
