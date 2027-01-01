// N3096 6.7 and 6.7.8. Different underlying types cannot share a typedef.
enum Segment : unsigned short;
enum Tick : long;
typedef enum Segment Count;
typedef enum Tick Count;
//! error@5:19
