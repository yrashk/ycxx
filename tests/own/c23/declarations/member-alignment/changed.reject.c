// N3096 6.2.7 and 6.7.2.3. The corresponding members have different alignments.
// FLAGS: -pedantic-errors
struct Entry { int index; alignas(8) int value; };
struct Entry { int index; alignas(16) int value; }; //! error:8
