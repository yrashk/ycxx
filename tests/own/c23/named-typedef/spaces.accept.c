// N3096 and N3220 6.2.3p1. A tag can share a spelling with a scalar typedef.
typedef int Count;
typedef struct Count { Count value; } Total;
