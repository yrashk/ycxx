// [dcl.align]/5: a member class's or local class's alignment weaker than its natural alignment,
// in a class template's specialization and in an ordinary class (#303).
// XFAIL: gcc GCC 16.2 accepts a request below the natural alignment.
template <class T> struct Outer {
  struct alignas(T) Unit { long long value; }; //! error
};
Outer<char>::Unit unit;

struct Plain {
  struct alignas(2) Unit { int value; }; //! error
};

void f() {
  struct alignas(1) Local { int value; }; //! error
}
