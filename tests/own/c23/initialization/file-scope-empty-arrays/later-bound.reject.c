// WG14 N3096 6.7.10p4. The later bound does not complete the initializer's type.
extern unsigned int summit_lanes[];
//! error[gcc]@+2:14
//! error[ycxx]@+1:31
unsigned int summit_lanes[] = {}; //! error[clang]:31
extern unsigned int summit_lanes[4]; //! error[clang]:21
