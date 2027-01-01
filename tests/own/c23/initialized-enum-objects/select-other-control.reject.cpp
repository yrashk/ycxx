// [dcl.enum] and [dcl.init]. A shared base does not convert one enum to another.
enum Drift : short { Behind = -23 };
enum Drift lag = Behind;
enum Gap : short { Wide = 41 };
typedef enum Gap Offset;
Offset other = lag;
//! error[ycxx]@6:16
//! error[gcc]@6:16
//! error[clang]@6:8
