// [over.ics.rank]/3.2.5 orders only sequences that yield similar types, one convertible to the
// other by a qualification conversion; [over.ics.rank]/4.1 leaves two conversions to bool, and
// two that convert none, to the other rules. #1852
int f(const void*);
int f(volatile void*);

int g(const int*);
int g(volatile int*);

int h(const int*);
int h(const volatile int*);

int k(bool);
int k(const void*);

int m(int);
int m(void*);

void use(int* p, double d) {
  f(p); //! error
  g(p); //! error
  h(nullptr); //! error
  k(d); // an arithmetic conversion to bool: f(const void*) is not viable
  m(0); // an exact match beats the null pointer conversion
  h(0); //! error
}
