// XFAIL: gcc GCC 16.2 accepts an explicit conversion in this list-initialization (#2694).
// [dcl.init.list] uses a copy-list-initialized result when the argument has an unrelated type.
struct Explicit { explicit operator int&(); };
void direct_list(Explicit source) {
  int& ref{source}; //! error
}
