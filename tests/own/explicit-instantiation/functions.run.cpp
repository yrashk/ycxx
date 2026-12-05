// #2394: explicit instantiation declarations and definitions of function template
// specializations and of member functions of class template specializations, in one unit
// ([temp.explicit]). The definition follows the declaration, and every declared
// specialization the unit uses has one, inline functions included ([temp.explicit]/12).
// EXIT: 0
template <class C> int get(C c) { return int(c) + 1; }
extern template int get<char>(char);
template int get<char>(char);

// The template arguments are deduced from the declared type ([temp.explicit]/8).
template <class T> T twice(T v) { return v + v; }
extern template long twice(long);
template long twice(long);

template <class T> inline T thrice(T v) { return v + v + v; }
extern template int thrice<int>(int);

template <class T> struct Box {
  T v;
  int size();
  int in_class() { return 7; }
};
template <class T> int Box<T>::size() { return int(sizeof(T)); }
extern template int Box<int>::size();
extern template int Box<int>::in_class();
template int Box<int>::size();

// An explicit specialization is not affected by a later explicit instantiation
// ([temp.explicit]/5 note, [temp.expl.spec]).
template <> int get<short>(short) { return 40; }
template int get<short>(short);

// An instantiation can follow a use ([temp.point]).
int early() { return twice(5); }
template int twice<int>(int);

namespace n {
template <class T> int in_ns(T) { return 3; }
template int in_ns<int>(int);
}  // namespace n

int main() {
  Box<int> b{1};
  if (get<char>('\0') != 1 || get(short(1)) != 40) return 1;
  if (twice(4L) != 8 || early() != 10 || thrice(2) != 6) return 2;
  if (b.size() != 4 || b.in_class() != 7) return 3;
  if (n::in_ns(0) != 3) return 4;
  return 0;
}

template int thrice<int>(int);
template int Box<int>::in_class();
