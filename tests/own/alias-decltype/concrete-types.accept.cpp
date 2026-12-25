// #1269 [temp.alias]/2, [temp.deduct.general]/7, [dcl.type.decltype]
// A `decltype` operand kept as written for a signature's symbol is substituted as written while
// arguments stay dependent. Once they are concrete the type is the operand's: the alias, or the
// trailing return type, is read again with them. Through an alias, a trailing return type, a
// class template's members, `sizeof`, overload resolution and a variable's type.
template <class A, class B> struct same { static constexpr bool value = false; };
template <class A> struct same<A, A> { static constexpr bool value = true; };
template <class T> T&& declval();
long g(int);
short g(char);
template <class T> using conv_t = decltype(g(T()));
template <class T> auto tr(T t) -> decltype(g(t));
template <class T> conv_t<T> al(T t);
template <class T> struct C { using m = conv_t<T>; conv_t<T> f(); auto h(T t) -> decltype(g(t)); };
static_assert(same<decltype(tr(1)), long>::value);
static_assert(same<decltype(tr('c')), short>::value);
static_assert(same<decltype(al(1)), long>::value);
static_assert(same<decltype(al('c')), short>::value);
static_assert(same<conv_t<char>, short>::value);
static_assert(same<C<int>::m, long>::value);
static_assert(same<decltype(C<char>().f()), short>::value);
static_assert(same<decltype(C<int>().h(1)), long>::value);
static_assert(sizeof(tr('c')) == sizeof(short) && sizeof(al(1)) == sizeof(long));
long ov(long); int ov(short);
static_assert(same<decltype(ov(tr('c'))), int>::value);
decltype(al('c')) var = 3;
static_assert(same<decltype(var), short>::value);
template <class... T> auto pk(T... t) -> decltype(g(t...));
static_assert(same<decltype(pk('c')), short>::value);
int main() { return 0; }
