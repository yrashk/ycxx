// [temp.deduct.call]/1: a braced list deduces nothing for a parameter of type `T`; with no other
// argument to deduce `T`, the template is not viable (#329).
template <class T>
void only(T);

void f() {
  only({1}); //! error: no matching function
}
