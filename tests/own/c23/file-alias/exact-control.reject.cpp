// [dcl.init.string]. The bound must accommodate the final null in C++.
// FLAGS: -pedantic-errors
typedef char Tag[3];
Tag exported = "xyz"; //! error
