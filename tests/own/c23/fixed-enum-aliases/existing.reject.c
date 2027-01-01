// N3096 6.7.2.2p6,p20 and 6.7.8.
enum q : short { s };
typedef enum q : short T;
//! error[ycxx]@3:24
//! error[gcc]@3:24
//! error[clang]@3:16
