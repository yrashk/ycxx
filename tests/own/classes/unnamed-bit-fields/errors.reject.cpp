// #307, [class.bit]: only an unnamed bit-field can have width zero (/1), its width is not
// negative, and, not being a data member, it has no default member initializer
// ([class.mem.general]/10).
struct Named { int a : 0; }; //! error
struct Negative { int : -1; }; //! error
struct Initialized { int : 3 = 1; }; //! error
struct Nonconstant { int n; int : n; }; //! error
