template<class T> void f(T x, T y) { /* ... */ }
struct A { /* ... */ };
struct B : A { /* ... */ };
void g(A a, B b) {
  f(a,b);           //! error: T deduced as both A and B
  f(b,a);           //! error: T deduced as both A and B
  f(a,a);           // OK, T is A
  f(b,b);           // OK, T is B
}
