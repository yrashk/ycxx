struct Slot;
typedef struct Slot Slot;
typedef union { Slot field; unsigned char bytes[17]; } Bucket;
//! error[ycxx]@3:17
//! error[gcc]@3:22
//! error[clang]@3:22
