// [dcl.init.list]. The product exceeds the native unsigned char range.
// FLAGS: -pedantic-errors
unsigned char bytes[] = {17 * 16}; //! error
