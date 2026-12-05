// [dcl.init.aggr]/1: a class with a private or protected direct non-static data member, or a
// private or protected direct base, is not an aggregate, so a list of its elements does not
// initialize it. Without a user-declared constructor, only its copy and move constructors take a
// list ([dcl.init.list]/3.7) (#2531).
class N {
  int v;
public:
  int get() const { return v; }
};
struct P {
protected:
  int v;
};
struct Base { int x; };
struct Private : private Base {};
struct Protected : protected Base {};
class Hidden {
  union { int i; float f; };
};

N n{1};  //! error
N m = {1};  //! error
P p{1};  //! error
Private r{Base{}};  //! error
Protected q{1};  //! error
Hidden h{1};  //! error
N two{N{}, N{}};  //! error
