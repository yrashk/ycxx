// N3096 6.7.5 and N3220 6.7.6. The record requires the alignment of int.
struct Sample { int code; int count; };
alignas(2) struct Sample wrong = {11, 17};
//! error[ycxx]@3:1
//! error[gcc]@3:26
//! error[clang]@3:1
