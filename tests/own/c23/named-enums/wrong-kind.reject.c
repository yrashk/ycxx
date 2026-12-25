// N3096 6.7.2.3. One tag cannot name a structure and an enumeration in the same scope.
struct Node;
enum Node { Ready };
//! error[ycxx]@3:6
//! error[gcc]@3:6
//! error[clang]@3:1
