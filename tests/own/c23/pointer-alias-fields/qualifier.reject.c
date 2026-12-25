// N3220 6.7.3.4p1 and 6.7.7.2p2. A const pointer and a pointer to const are different types.
typedef int *Cursor;
struct Range { const Cursor start; };
struct Range { const int *start; }; //! error:8
