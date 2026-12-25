// XFAIL: clang #3759 Clang accepts different referent tags despite N3220 6.2.7 and 6.7.3.4.
struct First;
struct Second;
struct Map { struct First **slot; };
struct Map { struct Second **slot; };
//! error[ycxx]@5:8
//! error[gcc]@5:21
// Clang normally anchors incompatible record definitions at the second tag.
//! error[clang]@5:8
