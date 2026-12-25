// N3220 6.7.3.4p1 and 6.7.4.1. Qualifying the alias qualifies the pointer.
typedef const int *View;
struct Window { volatile View start; View const edges[2]; };
struct Window { const int *volatile start; const int *const edges[2]; };
