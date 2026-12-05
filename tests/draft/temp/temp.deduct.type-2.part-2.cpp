template<int N>
struct A {
  template<class T> struct X {};
};

template<class T, int I, int J>
void select(typename A<I + J>::template X<T>);

template<int I = 1, int J = 2, class T>
void default_numbers(typename A<I + J>::template X<T>);

void check(A<3>::X<int> value) {
  select<int, 1, 2>(value);
  select<int>(value);  //! error
  default_numbers<1, 2, int>(value);
  default_numbers(value);  //! error
}
