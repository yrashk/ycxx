// N3220 6.2.7 and 6.7.3.4. The nested types differ in name, arity and alignment.
// XFAIL: clang #4405 Clang keeps the first definition even when the nested layout changes.
struct Brief { int code; };
struct Detailed { long sequence; unsigned flags; };
struct Envelope { struct Brief data; };
struct Envelope { struct Detailed data; };
//! error[ycxx]@6:8
//! error[gcc]@6:26
//! error[clang]@6:8
