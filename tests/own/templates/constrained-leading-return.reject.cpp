// [dcl.type.auto.deduct]/2: the deduced replacement type must satisfy the type-constraint.
template<class T> concept Integer = __is_same(T, int);
Integer auto f() { return true; }  //! error
