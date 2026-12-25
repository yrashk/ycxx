// [dcl.enum], [dcl.typedef] and [expr.cast]. The typedef names the cast destination.
typedef unsigned int Word;
typedef Word Count;
enum { Block = 64 * 1024, Capacity = (Count)(((Block) * 13) / 10), Next };
static_assert(Capacity == 85196 && Next == 85197);
