// #1191 [dcl.array]/1, [temp.dep.constexpr]/2-3, [temp.deduct.type]/5
// A function template's parameter may have an array bound that is a value-dependent expression
// other than a parameter. The bound is a non-deduced context: the element type or an explicit
// argument determines the parameters, and substitution checks the bound against the argument.
template <int M> int plus_one(int (&a)[M + 1]) { return M + a[M]; }

template <class T> int own_size(T (&a)[sizeof(T)]) { return int(sizeof(a)); }

template <class T> int halves(const T (&a)[sizeof(T) / 2]) { return int(sizeof(a) / sizeof(T)); }

// The bound's expression is part of the signature: these are two templates ([temp.over.link]/5).
template <int M> int pick(int (&)[M + 1]) { return 1; }
template <int M> int pick(int (&)[M * 2]) { return 2; }

int main() {
  int four[4] = {0, 0, 0, 9};
  if (plus_one<3>(four) != 12) return 1;
  char one[1]{};
  if (own_size(one) != 1) return 2;
  int ints[sizeof(int)]{};
  if (own_size(ints) != int(sizeof(ints))) return 3;
  const long ls[sizeof(long) / 2]{};
  if (halves(ls) != int(sizeof(long) / 2)) return 4;
  int five[5]{};
  if (pick<4>(five) != 1) return 5;
  int six[6]{};
  if (pick<3>(six) != 2) return 6;
  return 0;
}
