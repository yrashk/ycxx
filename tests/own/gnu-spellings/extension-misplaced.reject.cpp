// #791: `__extension__` begins a declaration; it is no decl-specifier, so it cannot follow one.
int __extension__ x; //! error
