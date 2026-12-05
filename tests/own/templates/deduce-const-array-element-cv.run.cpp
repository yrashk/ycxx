// #2513: an array's cv-qualifiers are its elements' ([basic.type.qualifier]/3), so `const T`
// matches `const char[2]` with T = char[2] ([temp.deduct.type]/8, [temp.spec.partial.match]).
// `std::remove_const_t<const char[2]>` relies on it when formatting a string literal.
// EXIT: 0
template <class T, class U> struct same { static constexpr bool v = false; };
template <class T> struct same<T, T> { static constexpr bool v = true; };

template <class T> struct rc { using type = T; static constexpr int k = 0; };
template <class T> struct rc<const T> { using type = T; static constexpr int k = 1; };
template <class T> struct rv { static constexpr int k = 0; };
template <class T> struct rv<volatile T> { using type = T; static constexpr int k = 1; };

static_assert(rc<const int>::k == 1);
static_assert(rc<const char[2]>::k == 1);
static_assert(same<rc<const char[2]>::type, char[2]>::v);
static_assert(same<rc<const int[2][3]>::type, int[2][3]>::v);
static_assert(rc<char[2]>::k == 0);
static_assert(rc<const char*>::k == 0);
static_assert(same<rv<const volatile int[4]>::type, const int[4]>::v);

template <class T> constexpr int deduced(const T&) { return same<T, char[3]>::v ? 1 : 0; }
static_assert(deduced("ab") == 1);

template <class T> int size_of(const T& t) { return sizeof(t); }

int main() {
  const char s[5] = "abcd";
  return size_of(s) == 5 ? 0 : 1;
}
