// [class.union.general]/1: a union cannot have base classes.
struct Base {
  int a;
};

struct Outer {
  union : Base {  //! error
    int x;
  } u;
};
