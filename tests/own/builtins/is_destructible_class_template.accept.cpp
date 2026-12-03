// #218 [meta.unary.prop], [temp.inst]: the destructibility traits complete a class template
// specialization they are asked about, and stay dependent in a template until substitution.
struct Provided { ~Provided() {} };
struct Throwing { ~Throwing() noexcept(false) {} };
struct Deleted { ~Deleted() = delete; };

template <class T> struct Holder { T t; };
static_assert(__is_nothrow_destructible(Holder<int>));
static_assert(__is_trivially_destructible(Holder<int>));
static_assert(__is_destructible(Holder<Provided>));
static_assert(!__is_trivially_destructible(Holder<Provided>));
static_assert(__is_destructible(Holder<Throwing>));
static_assert(!__is_nothrow_destructible(Holder<Throwing>));
static_assert(!__is_destructible(Holder<Deleted>));
static_assert(__is_nothrow_destructible(Holder<long>[3]));

// libycxx's std::destructible.
template <class T> concept destructible = __is_nothrow_destructible(T);
static_assert(destructible<Holder<long>>);
static_assert(!destructible<Holder<Throwing>>);
static_assert(!destructible<Deleted>);
static_assert(destructible<Deleted&>);

template <class T> constexpr bool trivially = __is_trivially_destructible(T);
static_assert(trivially<Holder<char>>);
static_assert(!trivially<Holder<Provided>>);

template <bool B> struct Answer { static constexpr bool value = B; };
template <class T> struct Query : Answer<__is_destructible(T)> {};
static_assert(Query<Holder<short>>::value);
static_assert(!Query<Holder<Deleted>>::value);

// A member function's dependent exception specification. A destructor's is #1268.
template <class T> struct Forwarding {
  void reset() noexcept(__is_nothrow_destructible(T));
};
static_assert(noexcept(Forwarding<int>().reset()));
static_assert(!noexcept(Forwarding<Throwing>().reset()));

// The selected prospective destructor decides ([class.dtor]/4).
template <class T> struct Optional {
  T payload;
  ~Optional() requires __is_trivially_destructible(T) = default;
  ~Optional() requires (!__is_trivially_destructible(T)) {}
};
static_assert(__is_trivially_destructible(Optional<int>));
static_assert(__is_nothrow_destructible(Optional<int>));
static_assert(!__is_trivially_destructible(Optional<Provided>));
static_assert(__is_nothrow_destructible(Optional<Provided>));

// Asked inside the specialization's own member function, once it is complete.
template <class T> struct Self {
  T x;
  static bool f() { static_assert(__is_nothrow_destructible(Self)); return __is_trivially_destructible(Self); }
};
bool self = Self<int>::f();

int main() {}
