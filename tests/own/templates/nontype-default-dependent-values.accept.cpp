// [temp.param]/16, [temp.arg.nontype], [temp.dep.constexpr], [expr.cond]
// A non-type template parameter's default that depends on earlier parameters: a concept-id,
// a variable template-id, and a conditional over either choosing between constants (#1779).
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

template <class T, class U> concept Same_size = sizeof(T) == sizeof(U);
template <class T> constexpr bool is_byte = sizeof(T) == 1;
enum class Kind { sized, unsized };
enum Plain { low = 1, high = 2 };

template <class T, bool B = Same_size<T, int>> struct Concept { static constexpr bool value = B; };
static_assert(Concept<int>::value);
static_assert(!Concept<char>::value);
static_assert(same<Concept<int>, Concept<int, true>>);

template <class T, int N = Same_size<T, int>> struct Converted { static constexpr int value = N; };
static_assert(Converted<int>::value == 1);
static_assert(Converted<char>::value == 0);

template <class T, bool B = is_byte<T>> struct Variable { static constexpr bool value = B; };
static_assert(Variable<char>::value);
static_assert(!Variable<int>::value);

template <class T, Kind K = Same_size<T, int> ? Kind::sized : Kind::unsized> struct Scoped { static constexpr Kind value = K; };
static_assert(Scoped<int>::value == Kind::sized);
static_assert(Scoped<char>::value == Kind::unsized);
static_assert(same<Scoped<int>, Scoped<int, Kind::sized>>);
static_assert(!same<Scoped<int>, Scoped<int, Kind::unsized>>);

template <class T, Plain P = is_byte<T> ? low : high> struct Unscoped { static constexpr Plain value = P; };
static_assert(Unscoped<char>::value == low);
static_assert(Unscoped<int>::value == high);
static_assert(same<Unscoped<int>, Unscoped<int, high>>);

template <class T, long N = (Same_size<T, int> && !is_byte<T>) ? 10 : 20u> struct Integral { static constexpr long value = N; };
static_assert(Integral<int>::value == 10);
static_assert(Integral<char>::value == 20);
static_assert(same<Integral<int>, Integral<int, 10>>);

template <int N, int M = N ? 1 : 2> struct Parameter { static constexpr int value = M; };
static_assert(Parameter<0>::value == 2);
static_assert(Parameter<5>::value == 1);

template <class T, Kind K = Same_size<T, int> ? Kind::sized : Kind::unsized> constexpr Kind function() { return K; }
static_assert(function<int>() == Kind::sized);
static_assert(function<char>() == Kind::unsized);
static_assert(function<char, Kind::sized>() == Kind::sized);

// Conditions that are operator expressions over earlier parameters.
template <class T, Kind K = !Same_size<T, int> ? Kind::sized : Kind::unsized> struct Negated { static constexpr Kind value = K; };
static_assert(Negated<char>::value == Kind::sized);
static_assert(same<Negated<int>, Negated<int, Kind::unsized>>);

template <int M, Kind K = (M > 2) ? Kind::sized : Kind::unsized> struct Compared { static constexpr Kind value = K; };
static_assert(Compared<4>::value == Kind::sized);
static_assert(Compared<1>::value == Kind::unsized);

template <class T, long N = (Same_size<T, int> || is_byte<T>) ? 10 : 20u> struct Disjunction { static constexpr long value = N; };
static_assert(Disjunction<char>::value == 10);
static_assert(Disjunction<short>::value == 20);
static_assert(same<Disjunction<int>, Disjunction<int, 10>>);
