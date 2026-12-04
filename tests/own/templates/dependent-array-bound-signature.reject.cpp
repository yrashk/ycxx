// #1191 [temp.deduct.general]/8, [temp.deduct.type]/5: a function parameter's value-dependent
// bound is not deduced; when it disagrees with the argument's bound, or is not positive, the
// candidate fails substitution and no other one matches.
template <int M> int plus_one(int (&)[M + 1]) { return M; }
template <class T> int own_size(T (&)[sizeof(T)]) { return 0; }

int main() {
  int four[4]{};
  plus_one<2>(four); //! error
  plus_one(four); //! error
  int two[2]{};
  own_size(two); //! error
}
