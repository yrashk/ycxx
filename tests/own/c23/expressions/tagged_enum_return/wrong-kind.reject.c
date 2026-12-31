// N3096 6.7.2.3. A structure tag cannot name an enumeration result.
struct Result { int value; };
enum Result local(void);
//! error[ycxx]@3:6
//! error[gcc]@3:6
//! error[clang]@3:1
