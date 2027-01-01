// N3220 6.7.3.3p6. This opaque declaration cannot also declare an object.
enum Status : int value;
//! error@2:19
//! error[clang]@2:13
