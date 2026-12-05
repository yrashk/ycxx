// #2596: a member function template's default argument that a template's definition reaches with
// dependent explicit template arguments is instantiated, and diagnosed, when the calling template
// is instantiated ([temp.inst]/12, [dcl.fct.default]).
struct NoMembers {};

struct Holder {
  template <class T> int f(int n = T::missing) const { return n; } //! error
};

template <class T> int call(const Holder& h) { return h.f<T>(); }
int use() { return call<NoMembers>(Holder{}); }
