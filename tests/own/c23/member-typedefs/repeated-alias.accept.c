// N3220 6.7.1p4 and 6.7.9p3. A repeated typedef for the same type remains usable.
typedef long Offset;
typedef signed long int Offset;
struct Span { Offset start; Offset end; };
