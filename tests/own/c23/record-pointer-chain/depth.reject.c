// N3220 6.2.7 and 6.7.7.2. A pointer and a pointer to that pointer differ.
struct Segment;
struct Index { struct Segment *head; };
struct Index { struct Segment **head; };
//! error[ycxx]@4:8
//! error[gcc]@4:23
//! error[clang]@4:8
