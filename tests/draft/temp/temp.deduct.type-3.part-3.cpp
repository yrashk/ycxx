template<bool E> struct Deduced {};
template<bool E> Deduced<E> f1(void (*)() noexcept(E));
template<bool> struct A { };
template<bool B> void f2(void (*)(A<B>) noexcept(B));

void g1();
void g2() noexcept;
void g3(A<true>);

void h() {
  Deduced<false> throwing_type = f1(g1);           // OK, E is false
  Deduced<true> non_throwing_type = f1(g2);           // OK, E is true
  f2(g3);           //! error: B deduced as both true and false
}
