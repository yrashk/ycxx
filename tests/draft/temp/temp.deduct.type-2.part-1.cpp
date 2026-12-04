template<class T>
struct A {
  template<class U> struct B {};
};

template<class U, class T>
void select(typename A<T>::template B<U>);

template<class T = int, class U>
void default_outer(typename A<T>::template B<U>);

void check(A<int>::B<long> value) {
  select<long, int>(value);
  select<long>(value);  //! error
  default_outer<int, long>(value);
  default_outer(value);  //! error
}
