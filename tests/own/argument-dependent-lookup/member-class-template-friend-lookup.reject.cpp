// #2109 [class.friend]/7, [basic.lookup.argdep]/4: a friend defined in a member class of a class
// template is not found by ordinary or qualified lookup, only by argument-dependent lookup
// through its class.
template <class T> struct O {
  struct N {
    friend int touch(const N&) { return 0; }
    friend int none() { return 0; }
  };
};
O<int>::N n;
int a = ::touch(n); //! error
int b = none(); //! error
int c = touch(n);
int main() {}
