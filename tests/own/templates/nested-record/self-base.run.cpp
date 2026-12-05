// #1187: a member class of a class template names itself in its own base-clause
// (`struct I : B<I>`). Its name is declared at the end of its class-head-name
// ([basic.scope.pdecl]/7), and in a specialization it names that specialization's member
// ([temp.dep.type]/1, [temp.inst]/3), defined in the class template or outside it.
// EXIT: 0
template <class D> struct B {
  static constexpr int tag = 1;
  int self_size() const { return sizeof(D); }
};
template <class D> struct Count { static constexpr int n = sizeof(D*) == sizeof(void*) ? 2 : 0; };

template <class T> struct O {
  struct I : B<I> {
    T value;
  };
  struct P : Count<P*>, B<P> {};
  struct J;
  struct K;
};
template <class T> struct O<T>::J : B<J> {
  T x, y;
};
template <class T> struct O<T*> {
  struct Q : B<Q> {
    T* p;
  };
};
template <class U> struct Inner {};
template <class T> struct Wrap {
  struct E : B<E>, Count<Inner<E>> {};
};

static_assert(O<int>::I::tag == 1);
static_assert(O<long>::P::n == 2);
static_assert(O<int>::J::tag == 1);
static_assert(O<int*>::Q::tag == 1);
static_assert(Wrap<char>::E::n == 2);
static_assert(!__is_same(O<int>::I, O<long>::I));
static_assert(__is_base_of(B<O<int>::I>, O<int>::I));
static_assert(!__is_base_of(B<O<long>::I>, O<int>::I));

int main() {
  O<int>::I i;
  O<long>::I l;
  O<int>::J j;
  int r = i.self_size() - int(sizeof(int));
  r += l.self_size() - int(sizeof(long));
  r += j.self_size() - int(2 * sizeof(int));
  return r;
}
