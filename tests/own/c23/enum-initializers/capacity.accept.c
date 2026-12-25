// N3096 6.5.4 and 6.7.8p3. The same parentheses delimit a cast type or group a value.
typedef unsigned int Word;
typedef Word Count;
enum { Block = 64 * 1024, Capacity = (Count)(((Block) * 13) / 10), Next };
static_assert(Capacity == 85196 && Next == 85197);
