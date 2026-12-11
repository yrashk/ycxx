template<class T1, class T2 = int> class A;
template<class T1 = int, class T2> class A;
static_assert(__is_same(A<>, A<int, int>));
