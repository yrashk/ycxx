// N3096 6.2.7 and 6.7.2.3. The second alias cannot change the enumerator value.
typedef enum Code { Failure = -1, Success = 1 } First;
typedef enum Code { Failure = -1, Success = 2 } Second;
//! error[gcc]@3:35
//! error[ycxx]@3:14
//! error[clang]@3:14
