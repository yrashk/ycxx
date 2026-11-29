// #1793: a member of a non-dependent base, named unqualified in a class template, still
// needs `this` and keeps its access ([class.mfct.non.static]/2, [class.access.base]). A base
// reached only through a dependent base is not searched ([temp.dep.general]/4).
struct Base {
  int s = 7;
  int load() const { return s; }
private:
  int hidden = 0;
};
template <class T> struct D : Base {
  static int f() { return load(); }  //! error
  static int g() { return s; }       //! error
  int h() const { return hidden; }   //! error
};
template <class T> struct Mid : Base {};
template <class T> struct E : Mid<T> {
  int g() const { return load(); }   //! error
};
int use(const D<int>& d) { return d.h(); }
int main() { return 0; }
