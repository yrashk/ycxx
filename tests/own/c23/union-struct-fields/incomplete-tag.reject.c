struct Slot;
typedef union { struct Slot field; unsigned char bytes[17]; } Bucket;
//! error[ycxx]@2:17
//! error[gcc]@2:29
//! error[clang]@2:29
