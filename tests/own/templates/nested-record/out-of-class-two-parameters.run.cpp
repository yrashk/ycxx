// #2535 regression: a member class of a class template defined outside it, under the class
// template's head (`template<class C, class T> class S<C, T>::sentry { … }`, [temp.mem.class]),
// as <ostream> defines `basic_ostream<C, T>::sentry`. The head belongs to the enclosing class
// template; the definition is no member class template ([temp.mem]/1).
template <class C, class T>
struct S {
  class sentry;
  C value;
  T scale;
  int write() const;
};

template <class C, class T>
class S<C, T>::sentry {
  const S& owner_;

public:
  explicit sentry(const S& owner) : owner_(owner) {}
  explicit operator bool() const { return owner_.value != C(); }
  int scaled() const { return int(owner_.value) * int(owner_.scale); }
};

template <class C, class T>
int S<C, T>::write() const {
  sentry s(*this);
  return s ? s.scaled() : -1;
}

// A class that is not a template can also have a member class template beside it (#340).
struct Plain {
  template <class U>
  struct M {
    U u;
  };
};

int main() {
  S<char, int> s{'\x03', 4};
  if (s.write() != 12) return 1;
  S<long, short> z{0, 2};
  if (z.write() != -1) return 2;
  Plain::M<int> m{5};
  return m.u == 5 ? 0 : 3;
}
