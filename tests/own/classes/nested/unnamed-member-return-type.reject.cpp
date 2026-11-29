// [dcl.fct]/12: types cannot be defined in a function return type.
struct Outer {
  struct { int x; } f();  //! error
};
