// #3717: deduction of P'[N] from a braced list takes each element on its own, so the elements
// must agree, and `{}` deduces nothing; a non-const lvalue reference cannot bind the array the
// list initializes, and a list longer than a fixed bound does not convert
// ([temp.deduct.call]/1, [over.ics.list]/6, /9).
template <class T, unsigned long N> unsigned long count(const T (&)[N]) { return N; }
template <class T, unsigned long N> unsigned long modify(T (&)[N]) { return N; }
template <class T> int three(const T (&)[3]) { return 3; }

unsigned long mixed = count({1, 2.0}); //! error
unsigned long empty = count({}); //! error
unsigned long lvalue = modify({1, 2}); //! error
int longer = three({1, 2, 3, 4}); //! error

int main() { return 0; }
