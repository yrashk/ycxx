// [dcl.fct]/12: types cannot be defined in a function return type.
struct Outer {
  struct { int x; } f();  //! error
  struct { int x; } (*fp)();  //! error
  struct { int x; } (&fr)();  //! error
  struct { int x; } (Outer::*pmf)();  //! error
  typedef struct { int x; } (*Fp)();  //! error
};
